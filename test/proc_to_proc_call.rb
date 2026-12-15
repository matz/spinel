class Rec
  def to_s = "rec"
end

def plain(r)
  opt = proc { |x| [:pr, x.to_s] }
  opt.to_proc.call(r)
end

def reassigned(s, r) = (opt = s; opt = proc { |x| [:pr, x.to_s] }; opt.to_proc.call(r))

def lam(r)
  opt = ->(x) { [:lam, x.to_s] }
  opt.to_proc.(r)
end

def sym(s, r) = (opt = s; opt = :to_s unless opt.nil?; opt.to_proc.call(r))

class V
  def initialize(o) = (@options = o)

  def reassign_proc(r)
    opt = @options[:k]
    opt = proc { |x| [:pr, x.to_s] }
    opt.to_proc.call(r)
  end
end

p plain(Rec.new), plain("s"), plain(2.5)
p reassigned(:ok?, Rec.new), reassigned(:ok?, "str")
p lam(Rec.new), lam(:q)
p sym(:ok?, Rec.new)
p V.new(k: :ok?).reassign_proc(Rec.new)
