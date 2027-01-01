require_relative "memops"
p MemOps.check
4.times do |op|
  MemOps.overflow(op)
rescue ArgumentError => e
  p e.class, e.message
end
