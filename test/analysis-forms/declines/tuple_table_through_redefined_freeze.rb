# The loop over a table of tuples is left as written: the program defines
# Array#freeze again (here it empties the receiver), so `[..].freeze` is no
# table of its literals (CRuby defines no readers).
class Array
  def freeze
    clear
    self
  end
end
class C
  [[:a, 1]].freeze.each { |n, v| attr_reader n }
end
p C.instance_methods(false)
