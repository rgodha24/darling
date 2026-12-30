#include "NewFile.h"
#include "exceptions.h"

#include <cstring>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

NewFile::NewFile(const std::string& path) : m_path(path)
{
	const size_t slash = path.rfind('/');
	m_temporary = (slash == std::string::npos ? "" : path.substr(0, slash + 1)) + ".darling-dmg.XXXXXX";
	m_fd = mkostemp(&m_temporary[0], O_CLOEXEC);
	if (m_fd < 0)
		throw io_error(path + ": " + strerror(errno));
}

NewFile::~NewFile()
{
	close(m_fd);
	if (!m_temporary.empty())
		unlink(m_temporary.c_str());
}

void NewFile::setSize(uint64_t size)
{
	if (ftruncate(m_fd, size) != 0)
		throw io_error(m_path + ": " + strerror(errno));
}

void NewFile::keep(bool overwrite)
{
	const mode_t mask = umask(0);
	umask(mask);
	if (fchmod(m_fd, 0666 & ~mask) != 0 || (overwrite ? rename(m_temporary.c_str(), m_path.c_str()) : link(m_temporary.c_str(), m_path.c_str())) != 0)
		throw io_error(errno == EEXIST ? strerror(EEXIST) : m_path + ": " + strerror(errno));
	if (overwrite)
		m_temporary.clear();
}
