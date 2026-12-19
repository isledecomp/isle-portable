#ifndef ISLE_PLATFORM_H
#define ISLE_PLATFORM_H

struct _dictionary_;

class IslePlatform {
public:
	virtual ~IslePlatform() = default;

	virtual void WriteDefaultConfig(_dictionary_* p_dictionary) {}
};

IslePlatform* Platform();

#endif // ISLE_PLATFORM_H
