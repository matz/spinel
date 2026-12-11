# A required uri library that the program never calls compiles none of the
# scheme classes' methods or the parsers' heavy tables: the scheme registry
# builds lazily on first lookup and the byte tables avoid Hash#merge, so
# requiring uri does not open URI::Generic, URI::FTP, or the other scheme
# subclasses at load time.
# absent: sp_FTP_merge sp_Generic_merge sp_Generic_route_from sp_Generic_normalize sp_URI_s_parse sp_RFC3986_Parser_s_default_regexp sp_RFC2396_Parser_s_build_pattern
require "uri"
puts "x"
