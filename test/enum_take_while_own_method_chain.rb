# A program's own Hash#take_while or Range#drop_while is called without the block of the each chained on it
class Hash
  def take_while = block_given? ? [:blocked] : [:plain]
end
class Range
  def drop_while = block_given? ? [:blocked] : [:plain]
end
h = {a: 1}
p h.take_while.each { |x| puts x }
p (1..3).drop_while.each { |x| puts x }
p h.take_while { true }
