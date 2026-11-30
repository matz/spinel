# A boxed value's #name is a NameError's Symbol where the error is raised in a
# method only a send reaches: a literal or a run-given name, through send,
# public_send or __send__, on self or on an object.
def pick(e) = [String, e][ARGV.size > 7 ? 0 : 1]
def caught
  e = begin; yield; nil; rescue => x; x; end
  p pick(e).name
end
def boom = (raise NameError.new("boom", :n_boom))
def bang = (raise NameError.new("bang", :n_bang))
class O
  def kab = (raise NoMethodError.new("kab", :n_kab))
  def zap = (raise NoMethodError.new("zap", :n_zap))
end
m = ARGV.size > 8 ? :puts : :bang
k = ARGV.size > 8 ? :to_s : :zap
caught { send(:boom) }
caught { send(m) }
caught { O.new.public_send(:kab) }
caught { O.new.__send__(k) }
