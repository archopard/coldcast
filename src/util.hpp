#ifndef UTIL_HPP
#define UTIL_HPP

#define PROTO(type, field) type field() const { return _##field; }
#define SETPROTO(type, field) \
	PROTO(type, field) \
	void set_##field(type value) { _##field = value; }
#define VPROTO(type, field) PROTO(const std::vector<type>&, field)
#define OPROTO(type, field) PROTO(std::optional<type>, field)

#define OPTSET(cond, value) (cond ? std::optional{value} : std::nullopt)

#endif
