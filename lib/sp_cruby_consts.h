/* The names of CRuby's constants, one table for the compiler and for the run time's const_get miss */
#ifndef SP_CRUBY_CONSTS_H
#define SP_CRUBY_CONSTS_H
#include <string.h>

/* The constants CRuby 4.0 holds under a builtin class or module (`constants(false)`, recursively, with etc,
   stringio, strscan, socket, io/console, fcntl and digest required, Linux's File::Constants and GMP_VERSION), in byte order;
   Errno's and the encodings' which encoding_const_name has are left out, and the platform families are matched by their prefix below */
static const char *const cruby_scoped_consts[] = {
  "AFTER_OUTPUT", "ALT_SEPARATOR", "APPEND", "AbstractSyntaxTree", "AccessError", "AllocationError", "AncillaryData",
  "ArithmeticSequence", "BIG5_HKSCS_2008", "BIG_ENDIAN", "BINARY", "Backtrace", "Base", "BasicObject",
  "Big5_HKSCS_2008", "Box", "Buffer", "COPYRIGHT", "CREAT", "CRLF_NEWLINE_DECORATOR", "CR_NEWLINE_DECORATOR", "Chain",
  "Class", "ClosedError", "CompatibilityError", "ConditionVariable", "ConsoleMode", "Constants", "Converter",
  "ConverterNotFoundError", "CoreSet", "CsWindows31J", "DEFAULT_PARAMS", "DEFAULT_SIZE", "DESCRIPTION", "DIG", "DIRECT",
  "DSYNC", "Default", "DomainError", "E", "EAGAINWaitReadable", "EAGAINWaitWritable", "EINPROGRESSWaitReadable",
  "EINPROGRESSWaitWritable", "ENGINE", "ENGINE_VERSION", "EPSILON", "EWOULDBLOCKWaitReadable",
  "EWOULDBLOCKWaitWritable", "EXCL", "EXTENDED", "EXTERNAL", "Entry", "Error", "EucCN", "EucJP", "EucJP_ms", "EucKR",
  "EucTW", "FIXEDENCODING", "FNM_CASEFOLD", "FNM_DOTMATCH", "FNM_EXTGLOB", "FNM_NOESCAPE", "FNM_PATHNAME",
  "FNM_SHORTNAME", "FNM_SYSCASE", "Formatter", "GID", "GMP_VERSION", "Generator", "Group", "HOST_ENDIAN", "I",
  "IFNAMSIZ", "IF_NAMESIZE", "IGNORECASE", "INET6_ADDRSTRLEN", "INET_ADDRSTRLEN", "INFINITY", "INSTRUCTION_NAMES",
  "INTERNAL", "INTERNAL_CONSTANTS", "INVALID_MASK", "INVALID_REPLACE", "Id", "Ifaddr", "Instance",
  "InstructionSequence", "InvalidByteSequenceError", "InvalidatedError", "IsolationError", "LF_NEWLINE_DECORATOR",
  "LITTLE_ENDIAN", "LOCAL_PEERCRED", "LOCKED", "Lazy", "Loader", "Location", "LockedError", "MAJOR_VERSION", "MANT_DIG",
  "MAPPED", "MAX", "MAX_10_EXP", "MAX_EXP", "MAX_LENGTH", "MCAST_BLOCK_SOURCE", "MCAST_EXCLUDE", "MCAST_INCLUDE",
  "MCAST_JOIN_GROUP", "MCAST_JOIN_SOURCE_GROUP", "MCAST_LEAVE_GROUP", "MCAST_LEAVE_SOURCE_GROUP",
  "MCAST_UNBLOCK_SOURCE", "MIN", "MINOR_VERSION", "MIN_10_EXP", "MIN_EXP", "MULTILINE", "MacCentEuro", "MacCroatian",
  "MacCyrillic", "MacGreek", "MacIceland", "MacRoman", "MacRomania", "MacThai", "MacTurkish", "MacUkraine", "MaskError",
  "MovedError", "MovedObject", "Mutex", "NAN", "NETWORK_ENDIAN", "NOATIME", "NOCTTY", "NOENCODING", "NOFOLLOW",
  "NONBLOCK", "NULL", "Node", "OPTS", "Option", "PAGE_SIZE", "PARTIAL_INPUT", "PATCHLEVEL", "PATH_SEPARATOR", "PI",
  "PLATFORM", "PRIORITY", "PRIVATE", "Passwd", "Port", "Producer", "Product", "Profiler", "Queue", "RADIX", "RDONLY",
  "RDWR", "READABLE", "READONLY", "RELEASE_DATE", "REQUIRE_MUTEX", "REVISION", "RSYNC", "RemoteError",
  "ResolutionError", "SEPARATOR", "SEPARATOR_PAT", "SHARED", "SHARE_DELETE", "SOMAXCONN", "SYNC", "Separator",
  "SizedQueue", "Stat", "Stateless_ISO_2022_JP", "Stateless_ISO_2022_JP_KDDI", "Status", "Sys", "TMPFILE", "TRUNC",
  "TimeoutError", "Tms", "UDPSource", "UID", "UNDEF_HEX_CHARREF", "UNDEF_MASK", "UNDEF_REPLACE", "UNICODE_VERSION",
  "UNIVERSAL_NEWLINE_DECORATOR", "UndefinedConversionError", "UnsafeError", "VERSION", "Version", "WNOHANG", "WRITABLE",
  "WRONLY", "WUNTRACED", "WaitReadable", "WaitWritable", "Waiter", "WeakKeyMap", "WeakMap",
  "XML_ATTR_CONTENT_DECORATOR", "XML_ATTR_QUOTE_DECORATOR", "XML_TEXT_DECORATOR", "YJIT", "Yielder", "ZJIT",
};
static inline int sp_cruby_scoped_const_p(const char *nm) {
  static const char *const families[] = { "AF", "PF", "SO", "SOL", "IP", "IPV6", "IPPROTO", "IPPORT", "TCP", "UDP",
    "MSG", "SOCK", "SCM", "INADDR", "IN6ADDR", "SHUT", "AI", "NI", "EAI", "IFF", "LOCK", "SEEK", "O", "F", "FD",
    "CLOCK", "RLIMIT", "RLIM", "PRIO", "SC", "PC", "CS", "LOG", NULL };
  const char *us = strchr(nm, '_');
  for (int i = 0; us && families[i]; i++)
    if (strlen(families[i]) == (size_t)(us - nm) && !strncmp(nm, families[i], (size_t)(us - nm))) return 1;
  int lo = 0, hi = (int)(sizeof cruby_scoped_consts / sizeof *cruby_scoped_consts) - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2, d = strcmp(nm, cruby_scoped_consts[mid]);
    if (!d) return 1;
    if (d < 0) hi = mid - 1;
    else lo = mid + 1;
  }
  return 0;
}

/* Object's constants in CRuby 4.0, with the same libraries required */
static const char *const cruby_top_consts[] = {
  "ARGF", "ARGV", "Addrinfo", "ArgumentError", "Array", "BasicObject", "BasicSocket", "Binding", "Class",
  "ClosedQueueError", "Comparable", "Complex", "ConditionVariable", "Data", "Digest", "Dir", "ENV", "EOFError",
  "Encoding", "EncodingError", "Enumerable", "Enumerator", "Errno", "Etc", "Exception", "FalseClass", "Fcntl",
  "Fiber", "FiberError", "File", "FileTest", "Float", "FloatDomainError", "FrozenError", "GC", "Hash", "IO",
  "IOError", "IPSocket", "IndexError", "Integer", "Interrupt", "Kernel", "KeyError", "LoadError", "LocalJumpError",
  "Marshal", "MatchData", "Math", "Method", "Module", "Mutex", "NameError", "NilClass", "NoMatchingPatternError",
  "NoMatchingPatternKeyError", "NoMemoryError", "NoMethodError", "NotImplementedError", "Numeric", "Object",
  "ObjectSpace", "Pathname", "Proc", "Process", "Queue", "RUBY_COPYRIGHT", "RUBY_DESCRIPTION", "RUBY_ENGINE",
  "RUBY_ENGINE_VERSION", "RUBY_PATCHLEVEL", "RUBY_PLATFORM", "RUBY_RELEASE_DATE", "RUBY_REVISION", "RUBY_VERSION",
  "Ractor", "Random", "Range", "RangeError", "Rational", "Refinement", "Regexp", "RegexpError", "Ruby", "RubyVM",
  "RuntimeError", "STDERR", "STDIN", "STDOUT", "ScanError", "ScriptError", "SecurityError", "Set", "Signal",
  "SignalException", "SizedQueue", "Socket", "SocketError", "StandardError", "StopIteration", "String", "StringIO",
  "StringScanner", "Struct", "Symbol", "SyntaxError", "SystemCallError", "SystemExit", "SystemStackError",
  "TCPServer", "TCPSocket", "TOPLEVEL_BINDING", "Thread", "ThreadError", "ThreadGroup", "Time", "TracePoint",
  "TrueClass", "TypeError", "UDPSocket", "UNIXServer", "UNIXSocket", "UnboundMethod", "UncaughtThrowError",
  "UnicodeNormalize", "Warning", "ZeroDivisionError",
};
static inline int sp_cruby_const_p(const char *nm) {
  for (size_t i = 0; i < sizeof cruby_top_consts / sizeof *cruby_top_consts; i++)
    if (!strcmp(nm, cruby_top_consts[i])) return 1;
  return sp_cruby_scoped_const_p(nm);
}
#endif
