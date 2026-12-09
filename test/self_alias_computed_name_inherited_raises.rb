# spinel: not-cruby -- CRuby copies the inherited f into C (C.new.f stays 1); Spinel raises NotImplementedError at the alias
# `alias_method m, m` of an inherited method copies it into the class, and the
# copy keeps its body when the ancestor's changes later. With a name the run
# gives, Spinel does not make that copy, so the alias raises
# NotImplementedError rather than answering the later body silently.
# NotImplementedError is a ScriptError.
class P
  def f = 1
end
class C < P
  def g = 1
  def self.keep(m) = alias_method(m, m)
end
class Q < P
  private :f
  def self.keep(m) = alias_method(m, m)
end
module M
  def self.keep(m) = alias_method(m, m)
end
[[C, :g], [C, :f], [Q, :f], [M, :to_s], [C, :nope]].each do |k, x|
  x = [x, :x][ARGV.size]
  p k.keep(x)
rescue NotImplementedError, NameError => e
  puts "#{e.class}: #{e.message}"
end
class P
  def f = 2
end
p C.new.f
