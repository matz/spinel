# A definer given its own name and no block defines nothing, and raises
class T
  begin
    define_singleton_method(:define_singleton_method)
  rescue ArgumentError => e
    puts e.message
  end
end
