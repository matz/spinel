# A reopened Array whose `freeze` of its own empties the receiver: the
# define_method loop over `[:a].freeze` is left as written, a define_method
# of a name no literal spells: refused. (CRuby defines nothing.)
class Array
  def freeze
    clear
    self
  end
end
class C
  [:a].freeze.each { |n| define_method(n) { 1 } }
end
p C.instance_methods(false)
