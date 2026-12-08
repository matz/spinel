# ENV read through a boxed value takes its key's String as ENV itself does:
# a Symbol, an Integer or nil raises TypeError, where a Hash of the
# environment answered a miss
ENV["SP_ENV_BOXED_KEY"] = "v"
d = ARGV.empty? ? ENV : { "SP_ENV_BOXED_KEY" => "v" }
%i[key? has_key? include? member? [] fetch delete assoc key].each do |m|
  [:SP_ENV_BOXED_KEY, 1, nil].each do |k|
    r = begin
      d.public_send(m, k).inspect
    rescue TypeError => e
      "TypeError: #{e.message}"
    rescue KeyError => e
      "KeyError"
    end
    puts "#{m} #{k.inspect}: #{r}"
  end
end
k = :SP_ENV_BOXED_KEY
p((d.key?(k) rescue $!.class), (d[k] rescue $!.class), (d.fetch(k) rescue $!.class), (d.delete(k) rescue $!.class))
p d.key?("SP_ENV_BOXED_KEY"), d["SP_ENV_BOXED_KEY"], d.assoc("SP_ENV_BOXED_KEY")
