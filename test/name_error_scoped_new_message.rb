# NameError from `new` on a missing scoped constant has the scoped name
module AS
  module In; end
  def self.inner
    In::Gone.new
  rescue NameError => e
    e.message
  end
end
class Holder; end
class Target; end

def m1 = AS::Missing.new
def m2 = AS::In::Gone.new(1)
def m3 = AS::Missing

[:m1, :m2, :m3].each do |m|
  begin
    send(m)
  rescue NameError => e
    p [e.class, e.message, e.name]
  end
end
p AS.inner

begin; AS::Missing.new; rescue NameError => e; p e.message; end
begin; x = AS::Missing.new; p x; rescue NameError => e; p e.message; end
begin; AS::In::Gone.new(1, 2) { }; rescue NameError => e; p e.message; end
begin; AS::Nope::Deep.new; rescue NameError => e; p e.message; end
begin; File::Missing.new; rescue NameError => e; p e.message; end
begin; Holder::Target.new; rescue NameError => e; p e.message; end
begin; ::Nope.new; rescue NameError => e; p e.message; end
begin; Nope.new; rescue NameError => e; p e.message; end
p AS::In.new rescue p $!.class
