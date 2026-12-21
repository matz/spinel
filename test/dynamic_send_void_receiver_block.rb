# A Kernel output call given a block (puts, print, p, warn, printf) returns
# nil, and a computed-name send on that nil evaluates its name and raises
# NoMethodError for a method nil lacks.
def with_puts = puts("a") { }
def with_print = print("b\n") { }
def with_p = p { }
def with_warn = warn { }
def with_printf = printf("c\n") { }
def nm
  puts "name"
  "upcase"
end
[:with_puts, :with_print, :with_p, :with_warn, :with_printf].each do |m|
  begin
    p send(m).public_send(nm)
  rescue NoMethodError => e
    puts e.message
  end
end
begin
  with_puts.send(nm)
rescue NoMethodError => e
  puts e.message
end
p with_puts.public_send(nm.sub("upcase", "nil?"))
puts("d") { }
