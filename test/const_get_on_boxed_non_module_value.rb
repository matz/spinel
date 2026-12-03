# const_get and const_defined? of a name written out on a boxed value: a
# module or class it holds answers as the call on its constant does, and
# a value that is no module raises NoMethodError for it, in the
# one-argument form and with the inherit flag alike.
module Base; LIMIT = 7; end
module Own; include Base; end
class Sub; SUBC = 4; end
[Sub, 5, nil, "s", Own, :x].each { |v| p((v.const_get(:SUBC) rescue $!.message)); p((v.const_defined?(:SUBC) rescue $!.message)); p((v.const_get(:LIMIT) rescue $!.message)); p((v.const_defined?("LIMIT", true) rescue $!.message)) }
h = { a: Own, b: 1 }
p h[:a].const_get(:LIMIT), h[:a].const_defined?(:LIMIT)
p((h[:b].const_get(:LIMIT) rescue $!.message))
p [Sub, 1].first.const_get(:SUBC)
[IO, 2].each { |v| p((v.const_get(:SEEK_SET) rescue $!.message)); p((v.const_defined?(:SEEK_SET, false) rescue $!.message)) }
def flag = ARGV.size > 5
[Own, Sub, 3.5].each { |v| p((v.const_get(:LIMIT, flag) rescue $!.message)) }
