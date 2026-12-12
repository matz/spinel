# A call on a boxed Time, Rational, Complex, Regexp, MatchData, Enumerator,
# Method, Proc, Queue or Mutex, or on a Range of Strings or Floats, with a
# count its method does not take raises CRuby's ArgumentError with the
# method's range, as the typed receiver does. Spinel raised NoMethodError
# ("undefined method 'year' for an instance of Time"). A receiver whose class
# lacks the method still raises NoMethodError, and the right count answers.
# A Queue and a SizedQueue share a kind: push, << and enq take one argument
# on a Queue and one or two on a SizedQueue, each raising with its own range.
# Range#last counts its arguments itself only between Integers. push counts
# them after it has evaluated them. An UnboundMethod shares Method's runtime
# id but has no receiver, unbind or curry: those still raise NoMethodError.
def try(label)
  r = yield
  p [label, :ran, r]
rescue ArgumentError => e
  p [label, e.class, e.message]
rescue NoMethodError => e
  p [label, e.class]
end

def two(a, b) = a

x = [Time.at(0).utc, Rational(1, 3), Complex(1, 2), /a(b)/, "ab".match(/a(b)/),
     [1, 2].each, method(:two), proc { |a| a }, Queue.new, Mutex.new,
     ("a".."c"), (1.0..2.0), :sym, SizedQueue.new(2), (1..3), method(:two).unbind]
t, r, c, re, md, en, me, pr, q, mu, sr, fr, sy, sq, ir, um = (0...x.size).map { |i| x[i + ARGV.size] }

try(:time_year1) { t.year(1) }
try(:time_round2) { t.round(1, 2) }
try(:rat_round3) { r.round(1, 2, 3) }
try(:rat_numerator1) { r.numerator(1) }
try(:cpx_real1) { c.real(1) }
try(:cpx_rect1) { c.rectangular(1) }
try(:re_source1) { re.source(1) }
try(:re_match0) { re.match }
try(:md_pre1) { md.pre_match(1) }
try(:md_captures1) { md.captures(1) }
try(:en_next1) { en.next(1) }
try(:en_size1) { en.size(1) }
try(:me_arity1) { me.arity(1) }
try(:me_owner1) { me.owner(1) }
try(:me_receiver1) { me.receiver(1) }
try(:um_receiver1) { um.receiver(1) }
try(:um_unbind1) { um.unbind(1) }
try(:um_curry3) { um.curry(1, 2, 3) }
try(:pr_arity1) { pr.arity(1) }
try(:pr_lambda1) { pr.lambda?(1) }
try(:q_empty1) { q.empty?(1) }
try(:q_length1) { q.length(1) }
try(:mu_locked1) { mu.locked?(1) }
try(:q_push0) { q.push }
try(:q_push2) { q.push(1, true) }
log = []
try(:q_push2_log) { q.push((log << :a; 1), (log << :b; 2)) { } }
p log
try(:q_shovel0) { q.<<() }
try(:q_enq0) { q.enq }
try(:sq_push0) { sq.push }
try(:sq_enq3) { sq.enq(1, true, 3) }
try(:sr_first2) { sr.first(1, 2) }
try(:fr_exclude1) { fr.exclude_end?(1) }
try(:ir_last2) { ir.last(1, 2) }
try(:sym_year1) { sy.year(1) }

p t.year, t.round(0).year, r.round(1), r.numerator, c.real, c.rectangular, re.source
p md.pre_match, md.captures, en.next, en.size, me.arity, me.owner, pr.arity, pr.lambda?
p q.empty?, q.length, mu.locked?, sr.first(2), fr.exclude_end?
p q.push(1).length, sq.push(1, true).length, (q << 2).length, sq.enq(2).length, ir.last(2)
