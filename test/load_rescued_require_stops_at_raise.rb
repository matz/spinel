# A file required by a statement that rescues its raise ends at the raise:
# what comes after it in the file has not run when the next statement
# does, a constant write, a def and a reopening alike. A file that does not
# raise runs whole.
require_relative "load_rescued_require_stops_at_raise_lib/stops" rescue nil
p Stops.new.tag
begin
  p stops_later
rescue NameError => e
  p e.class
end
begin
  p StopsA.new.more
rescue NoMethodError => e
  p e.class
end
x = (require_relative "load_rescued_require_stops_at_raise_lib/goes" rescue nil)
p x
p Goes.new.tag
p goes_later
