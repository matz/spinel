# An override of fork does not change what Thread.start does.
class << Thread
  def fork = :custom
end

p Thread.fork
p Thread.start(21) { |n| n * 2 }.value
