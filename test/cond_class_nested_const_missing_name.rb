# The NameError of a missing constant under a nested module of a class made
# under a condition names the module by its full name.
if ARGV.size < 100
  class Other
    module Holder; module Deep; end; end
    def self.part
      Holder::Part
    rescue NameError => e
      e.message
    end
    def self.deep
      Holder::Deep::X
    rescue NameError => e
      e.message
    end
  end
  module Top; end
end
p Other.part, Other.deep
begin
  Top::Nope
rescue NameError => e
  p e.message
end
begin
  Other::Holder::Q
rescue NameError => e
  p e.message
end
