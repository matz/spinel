# A defined? guard leaves only the call as the value to destructure.
# Run the live arm before storing either target, even when the call raises.
module Backend
  def self.pair
    [1, 2]
  end
end

def read_pair
  a = :left
  b = :right
  begin
    a, b = if defined?(AbsentBackend)
             [3, 4]
           elsif defined?(Backend)
             puts "calling"
             Backend.missing
           else
             [1, 2]
           end
  rescue NoMethodError => e
    p [e.name, a, b]
  end
end

read_pair
begin
  x, y = unless defined?(Backend)
           [3, 4]
         else
           Backend.missing
         end
rescue NoMethodError => e
  p e.name
end

x, y = defined?(Backend) ? Backend.pair : Backend.missing
p [x, y]
