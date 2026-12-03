# Encoding#names, Encoding.name_list and Encoding.aliases, with the names and
# aliases in CRuby's order. "locale" follows the environment in CRuby, so it
# is left out of what is printed.
require "set"

def no_locale(a) = a.reject { |n| n == "locale" }

Encoding.default_external = "UTF-8"
p no_locale(Encoding::UTF_8.names)
p Encoding::BINARY.names
p no_locale(Encoding::US_ASCII.names)
p Encoding::Shift_JIS.names, Encoding::EUC_JP.names, Encoding::ISO_8859_1.names
p Encoding.list.flat_map(&:names).include?("UTF-8")
Encoding.list.each { |e| puts no_locale(e.names).join(",") }

nl = no_locale(Encoding.name_list)
p nl.size, nl.first(8), nl.last(4)
names = Set.new(Encoding.name_list.map(&:downcase)).freeze
p names.include?("utf-8"), names.include?("shift_jis")

al = Encoding.aliases.reject { |k, _| k == "locale" }
p al.size, al.first(4), al.keys.last(3)
p al["CP65001"], al["BINARY"], al["eucJP"], al["external"]
p Encoding.find("cp65001"), Encoding.find("ASCII"), Encoding.find("sjis"), Encoding.find("BINARY")

e = [Encoding::EUC_JP, 1][ARGV.size]
p e.names

Encoding.default_external = "US-ASCII"
p no_locale(Encoding::US_ASCII.names), no_locale(Encoding::UTF_8.names)
p Encoding.aliases["external"], Encoding.aliases["filesystem"]
Encoding.default_internal = "ASCII-8BIT"
p Encoding::BINARY.names, Encoding.aliases["internal"]
