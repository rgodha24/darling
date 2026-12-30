#ifndef NEWFILE_H
#define NEWFILE_H
#include <stdint.h>
#include <string>

// A new file next to the one that it is going to be, which is removed unless keep() is called. Errors are io_error.
class NewFile
{
public:
	explicit NewFile(const std::string& path);
	~NewFile();
	NewFile(const NewFile&) = delete;
	NewFile& operator=(const NewFile&) = delete;

	int fd() const { return m_fd; }
	void setSize(uint64_t size);
	void keep(bool overwrite);
private:
	std::string m_path, m_temporary;
	int m_fd;
};

#endif
