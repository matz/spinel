require_relative "memerror"

begin
  MemoryFailure.memory
rescue NoMemoryError => e
  p [e.class, e.message]
end
begin
  MemoryFailure.overflow
rescue ArgumentError => e
  p [e.class, e.message]
end
3.times do |i|
  MemoryFailure.product(i)
rescue ArgumentError, NoMemoryError => e
  p [e.class, e.message]
end
