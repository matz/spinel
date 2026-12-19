# `p` of a constant that is not defined raises NameError before it prints;
# the call's value, read by tap, +, an Array literal and pp, is never made.
module Reports
  module Process
  end
end

begin
  (p Process::Y).tap { }
rescue NameError => e
  p e.class
end

begin
  (p Missing::Y).tap { }
rescue NameError => e
  p e.message
end

begin
  x = (p Missing::Y) + 1
  p x
rescue NameError => e
  p e.class
end

begin
  a = [(p Missing::Y)]
  p a
rescue NameError => e
  p e.class
end

begin
  (pp Missing::Y).tap { }
rescue NameError => e
  p e.class
end

p((p Reports::Process).tap { })
