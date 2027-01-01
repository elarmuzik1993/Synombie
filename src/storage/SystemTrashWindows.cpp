#include "synombie/storage/SystemTrash.h"

#if JUCE_WINDOWS

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
// clang-format off
    #include <windows.h>
    #include <objbase.h> // these need windows.h before them
    #include <shellapi.h>
    #include <shobjidl.h>
    #include <wrl/client.h>
// clang-format on

namespace synombie::storage
{

namespace
{
using Microsoft::WRL::ComPtr;

/** Stops a delete that would not go to the Recycle Bin. juce::File::moveToTrash() cannot: it turns off Windows'
    questions, so on a drive without a bin the folder would be gone for good. Lives on the stack of the call that
    uses it, so it counts no references. */
class OnlyToTheBin final : public IFileOperationProgressSink
{
public:
    bool wouldDelete = false;
    bool recycled = false;

    HRESULT STDMETHODCALLTYPE PreDeleteItem (DWORD flags, IShellItem*) override
    {
        if ((flags & TSF_DELETE_RECYCLE_IF_POSSIBLE) != 0)
            return S_OK;
        wouldDelete = true;
        return E_ABORT;
    }

    HRESULT STDMETHODCALLTYPE PostDeleteItem (DWORD, IShellItem*, HRESULT result, IShellItem* inTheBin) override
    {
        recycled = SUCCEEDED (result) && inTheBin != nullptr; // null when it was deleted for good
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** object) override
    {
        if (object == nullptr)
            return E_POINTER;
        const auto isOurs = id == __uuidof (IUnknown) || id == __uuidof (IFileOperationProgressSink);
        *object = isOurs ? static_cast<IFileOperationProgressSink*> (this) : nullptr;
        return isOurs ? S_OK : E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }

    HRESULT STDMETHODCALLTYPE StartOperations() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE FinishOperations (HRESULT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreRenameItem (DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostRenameItem (DWORD, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PreMoveItem (DWORD, IShellItem*, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostMoveItem (DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PreCopyItem (DWORD, IShellItem*, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostCopyItem (DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PreNewItem (DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostNewItem (DWORD, IShellItem*, LPCWSTR, LPCWSTR, DWORD, HRESULT, IShellItem*) override
    {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE UpdateProgress (UINT, UINT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE ResetTimer() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PauseTimer() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE ResumeTimer() override { return S_OK; }
};

ITrash::Moved recycle (const juce::File& folder)
{
    using Moved = ITrash::Moved;
    OnlyToTheBin sink; // before the operation, which holds it
    ComPtr<IShellItem> item;
    ComPtr<IFileOperation> operation;
    if (FAILED (SHCreateItemFromParsingName (folder.getFullPathName().toWideCharPointer(), nullptr,
                                             IID_PPV_ARGS (item.GetAddressOf())))
        || FAILED (CoCreateInstance (__uuidof (FileOperation), nullptr, CLSCTX_INPROC_SERVER,
                                     IID_PPV_ARGS (operation.GetAddressOf())))
        || FAILED (operation->SetOperationFlags (FOF_NO_UI | FOFX_ADDUNDORECORD | FOFX_RECYCLEONDELETE))
        || FAILED (operation->DeleteItem (item.Get(), &sink)))
        return Moved::failed;

    const auto performed = operation->PerformOperations();
    BOOL aborted = FALSE;
    operation->GetAnyOperationsAborted (&aborted);
    if (sink.wouldDelete)
        return Moved::wouldDelete;
    return SUCCEEDED (performed) && aborted == FALSE && sink.recycled ? Moved::yes : Moved::failed;
}

class RecycleBin final : public ITrash
{
public:
    Moved move (const juce::File& folder) override
    {
        const auto com = CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        const auto moved = recycle (folder);
        if (SUCCEEDED (com))
            CoUninitialize();
        return moved;
    }
};
} // namespace

std::shared_ptr<ITrash> systemTrash()
{
    return std::make_shared<RecycleBin>();
}

} // namespace synombie::storage

#endif
