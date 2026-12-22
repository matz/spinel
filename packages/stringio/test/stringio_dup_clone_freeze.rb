# StringIO#clone(freeze:): a copy is frozen when freeze: true says so; a
# frozen StringIO has no copy, whatever freeze: says.
require "stringio"

p StringIO.new(+"abc").clone(freeze: true).frozen?
p StringIO.new(+"abc").clone(freeze: false).frozen?
fz = StringIO.new(+"abc").freeze
[true, false, nil].each do |v|
  begin
    fz.clone(freeze: v)
  rescue => e
    p e.class
  end
end
