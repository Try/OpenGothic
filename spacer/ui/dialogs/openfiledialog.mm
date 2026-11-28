#include "openfiledialog.h"

#import <AppKit/AppKit.h>
#include <string>

#include "utils/fileutil.h"
#include "utils/installdetect.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

std::vector<std::filesystem::path>
OpenFileDialog::getOpenFileName(std::string_view path,
                               const std::initializer_list<std::pair<std::string_view, std::string_view>>& ext,
                               bool multiselect) {
  @autoreleasepool {
    NSOpenPanel* panel            = [NSOpenPanel openPanel];
    panel.canChooseFiles          = YES;
    panel.canChooseDirectories    = NO;
    panel.allowsMultipleSelection = multiselect;

    std::filesystem::path directory(path);
    if(path.empty()) {
      const auto appSupport = InstallDetect::applicationSupportDirectory();
      directory             = appSupport;
      if(!appSupport.empty()) {
        const std::filesystem::path systemDir(FileUtil::nestedPath(appSupport, {u"system"}, Tempest::Dir::FT_Dir));
        std::error_code error;
        if(std::filesystem::is_directory(systemDir, error))
          directory = systemDir;
        }
      }
    if(!directory.empty()) {
      panel.directoryURL = [NSURL fileURLWithFileSystemRepresentation:directory.c_str()
                                                          isDirectory:YES
                                                        relativeToURL:nil];
      }

    NSMutableArray<NSString*>* extensions = [NSMutableArray array];
    bool                       allFiles   = false;
    for(const auto& filter : ext) {
      auto patterns = filter.second;
      while(!patterns.empty()) {
        const auto separator = patterns.find(';');
        const auto pattern   = patterns.substr(0, separator);
        if(pattern == "*" || pattern == "*.*") {
          allFiles = true;
          } else if(pattern.starts_with("*.") && pattern.size() > 2 &&
                    pattern.find_first_of("*?", 2) == std::string_view::npos) {
          const std::string extension(pattern.substr(2));
          if(NSString* type = [NSString stringWithUTF8String:extension.c_str()])
            [extensions addObject:type];
          }
        if(separator == std::string_view::npos)
          break;
        patterns.remove_prefix(separator + 1);
        }
      }

    // Use filename extensions directly, including those without a registered content type.
    panel.allowedFileTypes = allFiles || extensions.count == 0 ? nil : extensions;

    if([panel runModal] != NSModalResponseOK)
      return {};

    std::vector<std::filesystem::path> ret;
    for(NSURL* url in panel.URLs) {
      if(const char* file = url.fileSystemRepresentation)
        ret.emplace_back(file);
      }
    return ret;
    }
  }
