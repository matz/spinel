# Kernel#gem answers by gem name, not by library name, and activates a gem once
def t(l)
  r = yield
  puts "#{l}: #{r.inspect}"
rescue Exception => e
  puts "#{l}: #{e.class} #{e.is_a?(LoadError)}"
end
t(:json) { gem "json" }
t(:minitest) { gem "minitest" }
t(:json_req) { gem "json", ">= 1.0" }
t(:sym) { gem :json }
t(:nil) { gem nil }
t(:missing) { gem "no_such_gem_zz" }
t(:set) { gem "set" }
t(:time) { gem "time" }
t(:time_again) { gem "time" }
t(:twice) { [gem("io-console"), gem("io-console")] }
t(:slash) { gem "io/console" }
t(:asup) { gem "activesupport" }
t(:boot) { gem "did_you_mean" }
# a gem name matches by case
t(:upper) { gem "Rake" }
t(:upper_loaded) { gem "JSON" }
t(:rescue) { begin; gem "no_such_gem_zz"; :no; rescue LoadError; :fallback; end }
t(:rescue_inst) { begin; gem "json"; :ok; rescue LoadError; :fallback; end }
require "securerandom"
t(:after_req) { gem "securerandom" }
require "net/http" rescue nil
t(:net) { gem "net-http" }
