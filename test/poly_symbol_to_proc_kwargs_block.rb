# The proc `to_proc` makes from a Symbol a boxed value holds hands its
# keywords and its block on to the method, as Symbol#to_proc's does; a
# trailing Hash stays a positional argument.
class Record
  def initialize = @n = 1
  def opt(h = {}, k: 0) = [h, k]
  def args(*a, **kw) = [a, kw]
  def blk = block_given? ? yield(@n) : :noblk
  def kw(k: 0) = k
  def each_n = yield(@n)
end

class Validator
  attr_reader :options

  def initialize(options = {})
    @options = options.dup
  end

  def pr(key) = options[key].to_proc
end

r = Record.new
v = Validator.new(opt: :opt, args: :args, blk: :blk, kw: :kw, each_n: :each_n)
p v.pr(:opt).call(r, k: 5)
p v.pr(:opt).call(r, { k: 5 })
p v.pr(:opt).call(r)
p v.pr(:args).call(r, 1, k: 2)
p v.pr(:args).call(r, 1, { k: 2 })
p v.pr(:blk).call(r) { |x| [:yielded, x] }
p v.pr(:blk).call(r)
p v.pr(:kw).call(r, k: 3)
p((v.pr(:kw).call(r, { k: 1 }) rescue $!.class))
b = proc { |x| x + 10 }
p v.pr(:each_n).call(r, &b)
p((v.pr(:each_n).call(r) rescue $!.class))
p v.pr(:opt).parameters
