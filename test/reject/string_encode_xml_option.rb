# spinel: reject-encode: String#encode with the xml: option
# XML escaping supports literal :text and :attr modes. The mode here
# depends on a command-line argument.
mode = ARGV.empty? ? :text : :attr
p "<a>".encode("UTF-8", xml: mode)
