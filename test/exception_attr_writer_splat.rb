# A splatted literal Array gives a visibility word, a removal or an alias the name
# of an exception's attribute writer: a write on a rescued value does not store.
class Splatted < StandardError
  attr_accessor :mark
  private(*%i[mark=])
end
module Taken
  attr_accessor :mark
  remove_method(*%w[mark=])
end
class Took < StandardError
  include Taken
end
class Sent < StandardError
  attr_accessor :mark
  send(:protected, *[:mark=])
end
class Swapped < StandardError
  attr_accessor :pin, :other
  alias_method(*%i[pin= other=])
end
[Splatted, Took, Sent].each do |k|
  begin
    raise k
  rescue Splatted, Took, Sent => e
    begin
      e.mark = 1
    rescue NoMethodError => n
      p n.class
    end
    p e.instance_variable_get(:@mark)
  end
end
begin
  raise Swapped
rescue Swapped, IOError => e
  begin
    e.pin = 1
  rescue NoMethodError
  end
  p e.instance_variable_get(:@pin)
end
