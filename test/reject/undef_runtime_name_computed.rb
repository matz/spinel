# spinel: reject-unsupported: Module#undef_method is not supported by AOT compilation
# ... where the name is one no literal of the program spells: which methods
# it may take away is not known when the program is compiled.
class Box
  def self.drop(name) = undef_method(name)
  def own = 1
end
Box.drop("o#{"wn"}".to_sym)
p Box.new.own
