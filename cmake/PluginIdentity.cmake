# The plugin's identity, in one place: the build, verify.sh and CI all read it from here.
# scripts/new-plugin.sh sets it when a new plugin starts from the template; edit it by hand after.
#
# Once a plugin has been released, never change its codes or bundle ID: hosts use them to find
# the plugin, and a change orphans every saved session that uses it.

set(DSPWS_PLUGIN_TARGET            DspWorkspaceGain)       # CMake target and project name
set(DSPWS_PLUGIN_PRODUCT_NAME      "DSP Workspace Gain")   # the name hosts show
set(DSPWS_PLUGIN_VERSION           0.1.0)
set(DSPWS_PLUGIN_COMPANY_NAME      "DSP Workspace")
set(DSPWS_PLUGIN_BUNDLE_ID         dev.dspworkspace.gain)
set(DSPWS_PLUGIN_MANUFACTURER_CODE Dspw)   # 4 characters, first one upper case; same for all your plugins
set(DSPWS_PLUGIN_CODE              Dwgn)   # 4 characters, exactly one upper case; unique per plugin
