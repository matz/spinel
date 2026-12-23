# A name with a NUL byte is not the String method before the NUL
# (no reopen)
class B < String
  L = ["upcase\0x", "chomp"].freeze
  L.each do |m|
    if m.respond_to?(m)
      class_eval <<~RUBY, __FILE__, __LINE__ + 1
        def #{m}_x = "x"
      RUBY
    end
  end
end
p B.instance_methods(false).sort
