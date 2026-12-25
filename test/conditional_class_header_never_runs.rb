unless ARGV.empty?
  class G; def hi; :g; end; end
end
begin
  p G.new.hi
rescue NameError => e
  p e.class
end
p defined?(G)
