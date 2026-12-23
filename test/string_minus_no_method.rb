# String has no `-`: CRuby's NoMethodError where the call runs, after its
# receiver and arguments, with the receiver and arguments it was given.
AMOUNT = 2
begin
  ::String.new("payload").send("-", AMOUNT + 1)
rescue NoMethodError => e
  p [e.class, e.name, e.receiver, e.args]
end

def raising_operand
  raise ArgumentError, "argument evaluated"
end
begin
  "payload".-(amount: raising_operand)
rescue => e
  puts "#{e.class}: #{e.message}"
end

def options
  puts "argument"
  {amount: 2}
end
begin
  "payload".-(**options)
rescue NoMethodError => e
  p [e.class, e.name, e.receiver, e.args]
end

begin
  "payload" - 2
rescue NoMethodError => e
  p [e.name, e.receiver, e.args]
end

value = String.new("payload")
begin
  value - raising_operand
rescue => e
  puts e.class
end

amount = 2
begin
  value&.-(amount)
rescue NoMethodError => e
  p e.receiver
end

begin
  String.new("payload") - 2
rescue NoMethodError => e
  p e.receiver
end

def text
  puts "receiver"
  "payload"
end
def amount2
  puts "argument"
  2
end
begin
  text - amount2
rescue NoMethodError => e
  p e.class
  p e.name
  p e.receiver
  p e.args
end
