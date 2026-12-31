#pragma once

#include <string>
#include <vector>

// Opens a native file dialog to select one or more mesh files (.stl/.ply/.obj/.off)
std::vector<std::string> openMeshFilesDialog();

// Opens a native directory picker dialog; returns empty string if cancelled
std::string openFolderDialog();
