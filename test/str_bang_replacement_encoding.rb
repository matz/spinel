# tr!, tr_s!, sub! and gsub! leave the receiver in the encoding the plain
# method answers in: a BINARY replacement's bytes make it ASCII-8BIT, through
# every way the receiver is held, where they stood in a String still called
# UTF-8.
def show(s) = puts("#{s.encoding} #{s.valid_encoding?} #{s.bytes.inspect}")

class Box
  attr_accessor :s
  def initialize(s) = @s = s
  def inside(to) = @s.tr!("b", to)
end

hi = "\xFF".b

# a local and its alias, as a statement and for the value
a = +"abbc"; other = a
a.tr!("b", hi)
show a; show other
a = +"abbc"; other = a
a.tr_s!("b", hi)
show a; show other
a = +"abbc"; r = a.tr!("b", hi)
show a; show r
a = +"abbc"; r = a.tr_s!("b", hi)
show a; show r
a << "d"
show a

# nothing to replace: tr! leaves the encoding, tr_s! takes the replacement's
a = +"abbc"; p a.tr!("z", hi).nil?; show a
a = +"abbc"; p a.tr_s!("z", hi).nil?; show a

# a text replacement, and a receiver BINARY already
a = +"abbc"; a.tr!("b", "é"); show a
a = "abbc".b; a.tr!("b", hi); show a
a = "ab\xFEbc".b; a.tr_s!("b", "x"); show a

# an instance variable, a global, a parameter
b = Box.new(+"abbc"); b.s.tr!("b", hi); show b.s
b = Box.new(+"abbc"); b.s.tr_s!("b", hi); show b.s
b = Box.new(+"abbc"); b.inside(hi); show b.s
$g = +"abbc"; $g.tr!("b", hi); show $g
def change(x, to) = x.tr_s!("b", to)
a = +"abbc"; change(a, hi); show a

# boxed: an element beside an Integer, a Hash value, one narrowed by is_a?
mixed = [+"abbc", 1]
mixed[0].tr_s!("b", hi); show mixed[0]
h = { k: +"abbc", n: 1 }
h[:k].tr!("b", hi); show h[:k]
x = [+"abbc", 1][0]
r = x.tr!("b", hi); show x; show r
def narrowed(x, to) = (x.tr!("b", to) if x.is_a?(String))
x = [+"abbc", 1][0]; narrowed(x, hi); show x

# after another bang in a chain
a = +"aBBc"; a.downcase!.tr!("b", hi); show a
a = +"aBBc"; r = a.downcase!.tr_s!("b", hi); show a; show r
x = [+"aBBc", 1][0]; x.downcase!.tr_s!("b", hi); show x

# sub! and gsub!: a statement, the value, a block, a Hash, an Enumerator
a = +"abbc"; other = a; a.sub!("b", hi); show a; show other
a = +"abbc"; other = a; r = a.sub!("b", hi); show other; show r
a = +"abbc"; r = a.gsub!(/b/, hi); show a; show r
a = +"abbc"; r = a.gsub!(/b/) { hi }; show a; show r
a = +"abbc"; r = a.gsub!("b", { "b" => hi }); show a; show r
a = +"abbc"; a.gsub!("b").with_index { |m, i| i == 0 ? hi : m }; show a
a = +"abbc"; a.gsub!("b").each { |m| hi }; show a
a = +"abbc"; r = a.sub!("z", hi); p r.nil?; show a
a = +"abbc"; r = a.sub!("b", "é"); show a; show r
b = Box.new(+"abbc"); r = b.s.gsub!("b", hi); show b.s; show r
def itself_of(x) = x
a = +"abbc"; itself_of(a).gsub!("b", hi); show a
a = +"aBBc"; r = a.downcase!.gsub!("b", hi); show a; show r
x = [+"abbc", 1][0]; r = x.gsub!("b", hi); show x; show r
x = [+"abbc", 1][0]; r = x.sub!(/b/) { hi }; show x; show r
