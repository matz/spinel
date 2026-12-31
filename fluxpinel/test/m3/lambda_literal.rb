def named(&b) = lambda(&b)
def anonymous(&) = lambda(&)
def dots(...) = lambda(...)

[:named, :anonymous, :dots].each do |name|
  begin
    p send(name) { 1 }.lambda?
  rescue ArgumentError => e
    p e.message
  end
  p send(name, &-> { 2 }).lambda?, send(name, &:to_s).lambda?
end
begin
  p lambda(&proc { 3 }).lambda?
rescue ArgumentError => e
  p e.message
end
p lambda { 4 }.lambda?, Kernel.lambda { 5 }.lambda?

class ForwardLambda
  def lambda(&b) = super
end
p ForwardLambda.new.lambda(&-> { 6 }).lambda?
