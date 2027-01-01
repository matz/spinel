# spinel: reject-unsupported: a prepended module's method of the name calls super
module W; def label = [:w, super]; end
class E
  def label = :o
  def self.change
    define_method(:label) { :n }
    nil
  end
  prepend W
end
class T < E; end
t = T.new
p t.label
T.change
p t.label
