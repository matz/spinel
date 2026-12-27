def unused(x = block_given?) = x
class K
  class_eval "def block_given? = :custom; def run = proc { block_given? }.call"
end
p K.new.run
p unused
