# Kernel#rand as a statement, its value unused, with a bound held in a value
# of more than one type: a bound that raises in rand(x)'s value raises here.
def t(v)
  rand(v)
  puts "no raise"
rescue FloatDomainError, ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
[0.0 / 0.0, 1.0 / 0.0, -1.0 / 0.0, "s", -1.5, 5, 2.5, nil, 0, 1..3].each { |v| t(v) }
n = 0.0 / 0.0
x = n
x = "s" if ARGV.size > 99
begin
  rand(x)
  puts "no raise"
rescue FloatDomainError => e
  puts e.message
end
