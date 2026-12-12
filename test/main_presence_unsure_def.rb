# A receiverless respond_to? or defined? on main answers by whether a
# top-level def the run may skip has run, of any visibility or on main's
# singleton: the def's version cell.
ARGV.size > 0 && (def qa = 2)
p respond_to?(:qa)
p respond_to?(:qa, true)
p self.respond_to?(:qa, true)
p respond_to?("qa", true)
p [respond_to?(:qa, true), defined?(qa)]
[1].each { p respond_to?(:qa, true) }
p defined?(qa)
ARGV.empty? || (def qb = 3)
p [respond_to?(:qb, true), defined?(qb), (qb rescue :none)]
x = ARGV.size > 0 ? (def qc = 4) : nil
p [x, respond_to?(:qc, true), defined?(qc)]
p [(ARGV.size > 0 && (def qd = 5)), respond_to?(:qd, true), defined?(qd), respond_to?(:qd, false)]
2.times { |i| (i == 1 && ARGV.empty?) && (def qe = 6); p [respond_to?(:qe, true), defined?(qe)] }
p [respond_to?(:qe, true), defined?(qe), qe]
ARGV.size > 0 && (public def qg = 8)
p [respond_to?(:qg), respond_to?(:qg, true), defined?(qg)]
ARGV.size > 0 && (def self.qh = 9)
p [respond_to?(:qh), respond_to?(:qh, true), defined?(qh), self.respond_to?(:qh)]
public
ARGV.size > 0 && (def qi = 10)
private
p [respond_to?(:qi), respond_to?(:qi, true), defined?(qi)]
p [(ARGV.empty? && (def qf = 7)), respond_to?(:qf, true), defined?(qf), qf]
p [(ARGV.empty? && (public def qm = 2)), respond_to?(:qm), respond_to?(:qm, true)]
p [(ARGV.empty? && (def self.qn = 2)), respond_to?(:qn), respond_to?(:qn, true), defined?(qn)]
