# An alias whose new name is built at run time puts the builtin `[]=`
# back: a multiple-assignment index target keeps the builtin store.
class Hash
  alias orig []=
  def []=(k, v)
    puts "mine"
    orig(k, v)
  end
  alias :"[#{"]="}" orig
end
h = {}
h[:a], h[:b] = 1, 2
p h
