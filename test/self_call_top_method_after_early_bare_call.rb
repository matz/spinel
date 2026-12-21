# `self.m` of a top-level def in a class method body, where a bare call of
# the name may run before the def
mapx if ARGV.size > 99
def mapx = :top_mapx
class E
  def c = self.mapx
  def d = mapx
  def e = self&.mapx
end
p E.new.c, E.new.d, E.new.e
