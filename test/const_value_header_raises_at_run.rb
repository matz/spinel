# A path header over a constant that a write under a condition may have given
# a value: TypeError where the write has run, the module where it has not.
module M
  if ARGV.empty? then A = "Module" end
  if ARGV.size > 3 then B = 1 end
  C = :sym unless ARGV.size > 3
end
begin
  module M::A
    puts "not reached"
  end
rescue TypeError => e
  puts e.class, e.message.lines.first
end
module M::B
  puts "in the second"
end
begin
  class M::C
    def x = 1
  end
rescue TypeError => e
  puts e.message.lines.first
end
puts "after"
