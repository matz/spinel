# Threads register schemes and look them up at once.
require "uri"
ths = 8.times.map do |t|
  Thread.new do
    60.times.count do |i|
      URI.register_scheme("X#{t}Y#{i}", URI::HTTP)
      URI.scheme_list.key?("X#{t}Y#{i}") && URI.parse("x#{t}y#{i}://a/b").is_a?(URI::HTTP)
    end
  end
end
p ths.map(&:value), URI.scheme_list.size
