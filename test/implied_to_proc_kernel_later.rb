# A block argument at top level before a later Kernel#to_proc: TypeError
# there, and the Kernel method converts once its def has run.
class Plain
end

p(([2].map(&Plain.new) rescue $!.message))
module Kernel
  def to_proc = proc { |x| x * 8 }
end
p [2].map(&Plain.new)
