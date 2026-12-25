# A send of a computed name lists a method whose signature takes an Integer or nil among its arms. An argument of
# another class there builds, and the arm that runs is the one the name gives.
#: (Integer?) -> Symbol
def ws(x)
end

#: (Float?) -> Symbol
def fs(x)
end

axs = [[1], 0]
class AnyM
  def ===(a) = a == 0 || a.send([:==, :itself][ARGV.size], [1])
end
anym = AnyM.new
p(case axs[0]; when anym then :w; else :no; end)

axs.each { |a| p a.send([:==, :itself][ARGV.size], [1]) }
axs.each { |a| p a.send([:==, :itself][ARGV.size], "s") }
axs.each { |a| p a.send([:==, :itself][ARGV.size], { a: 1 }) }
axs.each { |a| p a.send([:==, :itself][ARGV.size], 0) }
axs.each { |a| p a.send([:==, :itself][ARGV.size], nil) }
