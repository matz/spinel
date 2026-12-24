# respond_to? of a runtime name on a constant holding an instance, ahead of
# and after a later def
class L; end
OBJ = L.new
NM = %i[a z]
def t = NM.map { |m| OBJ.respond_to?(m) }
p t
p NM.map { |m| OBJ.respond_to?(m) }
p %w[a z].map { |m| L.new.respond_to?(m) }
class L; def a = 1; end
p t
p NM.map { |m| OBJ.respond_to?(m) }

class M
  def mine = NM.map { |m| respond_to?(m) }
  def own = NM.map { |m| self.respond_to?(m, true) }
end
p M.new.mine, M.new.own
class M; def a = 1; end
p M.new.mine, M.new.own

# the name in other scopes too: a number, a class
class N; end
module Far; HELD = 5; end
class Deep; class Down; HELD = N; end; end
HELD = N.new
module Near
  HELD = N.new
  def self.held = NM.map { |m| HELD.respond_to?(m) }
end
module Path; end
Path::ITEM = N.new
ONCE ||= N.new
def held = [HELD, Near::HELD, Path::ITEM, ONCE].map { |o| NM.map { |m| o.respond_to?(m) } }
def each_held = [NM.map { |m| HELD.respond_to?(m) }, Near.held,
                 NM.map { |m| Path::ITEM.respond_to?(m) }, NM.map { |m| ONCE.respond_to?(m) },
                 NM.map { |m| Far::HELD.respond_to?(m) }, NM.map { |m| Deep::Down::HELD.respond_to?(m) }]
p held, each_held
class N; def a = 1; end
p held, each_held
module Far; def self.a = 2; end
def N.z = 3
p each_held
