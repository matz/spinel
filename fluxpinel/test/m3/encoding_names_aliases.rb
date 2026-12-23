# Encoding.name_list, Encoding.aliases, and Encoding#names.

def no_locale(a)
  a.reject { |n| n == "locale" }
end

Encoding.default_external = "UTF-8"
p no_locale(Encoding::UTF_8.names)
p Encoding::BINARY.names
p no_locale(Encoding::US_ASCII.names)
p Encoding::UTF_8.names.first.frozen?

nl = no_locale(Encoding.name_list)
p nl.size, nl.first(8), nl.last(4), nl.first.frozen?
p nl.include?("UTF-8"), nl.include?("BINARY"), nl.include?("external"), nl.include?("internal")
nl << 123
p nl.last

al = Encoding.aliases.reject { |k, _| k == "locale" }
p al.size, al.to_a.first(4), al.keys.last(3)
p al.keys.first.frozen?, al.values.first.frozen?
p al["CP65001"], al["BINARY"], al["eucJP"], al["external"], al["internal"]
al[:extra] = 1
p al[:extra]

Encoding.default_external = "US-ASCII"
p no_locale(Encoding::US_ASCII.names), no_locale(Encoding::UTF_8.names)
p Encoding.aliases["external"], Encoding.aliases["filesystem"]

Encoding.default_internal = "ASCII-8BIT"
p Encoding::BINARY.names, Encoding.aliases["internal"]
Encoding.default_internal = nil
p Encoding.aliases["internal"]

Encoding.default_external = "UTF-8"
Encoding.default_internal = nil
Encoding.default_external = "internal"
p Encoding.default_external
Encoding.default_external = "UTF-8"
Encoding.default_internal = "ISO-8859-1"
Encoding.default_external = "internal"
p Encoding.default_external
Encoding.default_internal = nil
Encoding.default_external = "UTF-8"

Encoding.default_internal = nil
Encoding.default_external = "Internal"
p Encoding.default_external
Encoding.default_external = "UTF-8"
Encoding.default_external = "EXTERNAL"
p Encoding.default_external
Encoding.default_internal = "Locale"
p Encoding.default_internal
Encoding.default_internal = nil
Encoding.default_external = "FileSystem"
p Encoding.default_external
Encoding.default_external = "UTF-8"
