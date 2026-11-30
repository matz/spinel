# A class_eval string in the class body writes the state: the text, known
# now, is grafted into the body ahead of the walk (declare_class_eval_texts),
# and the macro reading the state follows the write as CRuby runs it, so
# SIZE is calc_b_size's 2. (The program used to be refused by accident: the
# class_eval call the graft replaced, left without a parent, read to the
# scan of the program's changes as the top level's, a change of Class#const_set.)
module Consts
  def kind(k = nil)
    return @kind if k.nil?
    @kind = k
  end
  def constant(c)
    const_set(c, public_send(["calc", kind, c.to_s.downcase].join("_")))
  end
end
class Calc
  extend Consts
  def self.calc_a_size = 1
  def self.calc_b_size = 2
  kind :a
  class_eval "@kind = :b"
  constant :SIZE
end
p Calc::SIZE
