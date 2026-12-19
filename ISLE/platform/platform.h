#ifndef ISLE_PLATFORM_H
#define ISLE_PLATFORM_H

struct _dictionary_;

class IslePlatform {
public:
	struct InputProfile {
		bool m_startIsPause;
		bool m_leftStickMovesCursor;
		bool m_dpadMovesCursor;
		bool m_drawCursorOnly;
	};

	virtual ~IslePlatform() = default;

	virtual void WriteDefaultConfig(_dictionary_* p_dictionary) {}
	virtual void ApplyConfig(_dictionary_* p_dictionary) {}
	virtual void OnStartup() {}
	virtual InputProfile GetInputProfile() { return {true, false, true, false}; }
};

IslePlatform* Platform();

#endif // ISLE_PLATFORM_H
