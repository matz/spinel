# A computed send's block argument is converted once, whatever expression gives it, and before the call is found to
# reach no method.
$log = []
class Kc; def self.to_proc = ($log << :class; proc { |*x| [:kc, *x] }); end
class Co; def to_proc = ($log << :object; proc { |*x| [:co, *x] }); end
class U; def one(*a, **k) = [a, k, block_given? ? yield(1) : nil]; end
class W; def one(*a, &) = [:w, a, [1, 2].map(&)]; end

def try
  r = begin
    yield
  rescue NoMethodError, TypeError => e
    [e.class, e.message]
  end
  p r, $log
  $log.clear
end

n0 = 0
[U.new, W.new].each do |r|
  [Kc, Co.new, proc { |*x| [:p, *x] }].each do |t|
    %i[one two].each do |n|
      try { r.send(n, &(t if n0 == 0)) }
      try { r.__send__(n.to_s, **{}, &(begin; t; end)) }
      try { (x = r.public_send(n, 5, &t); x) }
    end
  end
end
