# The String expression used to run for the message only. Its value
# also belongs to the exception and must survive evaluation of the args.
def read_text
  p :read
  "hi".upcase
end

begin
  read_text.not_found("x".upcase)
rescue NoMethodError => e
  p e.name, e.receiver, e.args, e.message
end

begin
  "hi".upcase.nope(1)
rescue NoMethodError => e
  p e.receiver, e.args
end

alias say puts
begin
  "q".say(1)
rescue NoMethodError => e
  p e.message
end
