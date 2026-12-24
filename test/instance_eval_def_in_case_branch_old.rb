class K; end
K.instance_eval do
  case ARGV.size
  when 0 then def a = 1
  else def b = 2
  end
end
p K.respond_to?(:a), K.respond_to?(:b)
