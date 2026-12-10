kcoreaddons_add_plugin(bnd-backend SOURCES BndBackend.cpp INSTALL_NAMESPACE "discover")
target_link_libraries(bnd-backend PRIVATE Discover::Common Qt::Core Qt::Gui KF6::CoreAddons KF6::ConfigCore)
set(BND_COMMAND "/usr/local/libexec/bnd-gnome-software/bnd" CACHE FILEPATH "Path to the BND helper")
target_compile_definitions(bnd-backend PRIVATE BND_COMMAND="${BND_COMMAND}")
