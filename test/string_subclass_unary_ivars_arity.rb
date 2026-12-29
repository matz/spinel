# String subclass dedup checks argument count and evaluates arguments, and
# unary copies (+@, -@, dedup, encode) leave instance variables unset (nil).

class B < String; end
b = B.new("hi")
p [:dedup_arg, (begin; b.dedup(puts(:seen)); rescue ArgumentError => e; [e.class, e.message]; end)]
p [:dedup_2args, (begin; b.dedup(puts(:a1), puts(:a2)); rescue ArgumentError => e; [e.class, e.message]; end)]
p [:uminus_arg, (begin; b.send(:-@, puts(:seen2)); rescue ArgumentError => e; [e.class, e.message]; end)]
p [:uplus_arg, (begin; b.send(:+@, puts(:seen3)); rescue ArgumentError => e; [e.class, e.message]; end)]

class N < String
  attr_reader :n, :f, :flag, :sym
  def initialize(s)
    super
    @n = 7
    @f = 2.5
    @flag = true
    @sym = :ok
  end
  def n_method = @n
end

nx = N.new("x")
p [:n_orig, nx.class, nx.n, nx.n_method, nx.f, nx.flag, nx.sym, nx.frozen?]

m = -nx
p [:n_uminus, m.class, m.n, m.n_method, m.f, m.flag, m.sym, m.frozen?, m.equal?(nx)]
p [:n_uminus_ivdef, m.instance_variable_defined?(:@n)]

d = nx.dedup
p [:n_dedup, d.class, d.n, d.n_method, d.f, d.flag, d.sym, d.frozen?, d.equal?(nx)]

nf = N.new("y").freeze
mf = -nf
p [:nf_uminus, mf.class, mf.n, mf.n_method, mf.f, mf.flag, mf.sym, mf.frozen?, mf.equal?(nf)]

pu = +nx
p [:n_uplus, pu.class, pu.n, pu.n_method, pu.f, pu.flag, pu.sym, pu.frozen?, pu.equal?(nx)]

pf = +nf
p [:nf_uplus, pf.class, pf.n, pf.n_method, pf.f, pf.flag, pf.sym, pf.frozen?, pf.equal?(nf)]

en = nx.encode("UTF-8")
p [:n_encode, en.class, en.n, en.n_method, en.f, en.flag, en.sym]

class SubN < N; end
sn = SubN.new("z")
sm = -sn
p [:subn_uminus, sm.class, sm.n, sm.n_method, sm.f, sm.flag, sm.sym, sm.frozen?]
