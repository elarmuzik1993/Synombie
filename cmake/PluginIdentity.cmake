# The plugin's identity, in one place: the build, verify.sh and CI all read it from here.
# scripts/new-plugin.sh sets it when a new plugin starts from the template; edit it by hand after.
#
# Once a plugin has been released, never change its codes or bundle ID: hosts use them to find
# the plugin, and a change orphans every saved session that uses it.

set(SYNOMBIE_PLUGIN_TARGET            SYNOMBIE)       # CMake target and project name
set(SYNOMBIE_PLUGIN_PRODUCT_NAME      "SYNOMBIE")   # the name hosts show
set(SYNOMBIE_PLUGIN_VERSION           0.1.0)
set(SYNOMBIE_PLUGIN_COMPANY_NAME      "Monolit Beatz")
set(SYNOMBIE_PLUGIN_BUNDLE_ID         com.monolitbeatz.synombie)
set(SYNOMBIE_PLUGIN_MANUFACTURER_CODE Mbds)   # 4 characters, first one upper case; same for all your plugins
set(SYNOMBIE_PLUGIN_CODE              Synb)   # 4 characters, exactly one upper case; unique per plugin
