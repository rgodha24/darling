#ifndef HDIUTIL_H
#define HDIUTIL_H
#include <string>

// The verbs of hdiutil(1) that are not in main-hdiutil.cpp. argv[0] is the verb; the result is the exit status.
int doCreate(int argc, char** argv);
int doConvert(int argc, char** argv);
int doResize(int argc, char** argv);
int doVerify(int argc, char** argv);

// Prints the usage and ends the program.
[[noreturn]] void printHelp();
// Text as the content of an XML element.
std::string xmlEscaped(const std::string& text);

#endif
