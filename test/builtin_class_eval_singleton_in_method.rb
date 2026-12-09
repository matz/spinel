class String
  def install
    String.class_eval do
      def self.marker = 7
    end
  end
end

"a".install
p String.marker

class Array
  def install_marker
    Array.class_eval { def self.array_marker = 11 }
  end
end

[].install_marker unless ARGV.empty?
begin
  p Array.array_marker
rescue NoMethodError
  puts "missing"
end

[].install_marker
p Array.array_marker
