# A class's own `def self.<` answers for a class read out of an Array, and a
# class without one answers Module's comparison.
class K
  def self.<(o) = [:own, o]
  def self.>=(o) = :ge
end
class L < K
  def self.<(o) = :l
end
class N; end
class V
  def <(o) = :v
end

def try
  yield
rescue => e
  e.class
end

xs = [K, L, N, String, Comparable, V.new, 3]
xs.each { |c| p try { c < N } }
xs.each { |c| p try { c >= N } }
xs.each { |c| p try { c <= N } }
xs.each { |c| p try { c > N } }
xs.each { |c| puts((c.is_a?(Module) && c < N) ? "yes" : "no") }
os = [Object, 5]
xs.each { |c| p try { c < os[0] } }
xs.each { |c| p try { c < os[1] } }
