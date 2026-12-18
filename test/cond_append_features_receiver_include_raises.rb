# spinel: not-cruby -- K.include(M) whose module's conditional append_features ran raises NotImplementedError (CRuby calls the hook); the .expected is authored
# Where the def did not run, the include mixes the module in.
module M
  def self.append_features(base) = p([:af, base]) if ARGV.empty?
end
module Q
  def self.append_features(base) = p([:qf, base]) if ARGV.size > 99
  def q = :q
end
class K; end
class J; end
J.include(Q)
p J.new.q
at_exit { p $!.class, $!.message, K.include?(M); $stdout.flush; exit!(0) }
K.include(M)
