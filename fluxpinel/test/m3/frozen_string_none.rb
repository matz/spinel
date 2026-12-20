# A file with no frozen_string_literal comment: its plain literals are
# frozen by default, and an interpolated literal is not.

p "a".frozen?, "b#{1}".frozen?
begin
  "c" << "d"
rescue FrozenError => e
  puts e.class
end
