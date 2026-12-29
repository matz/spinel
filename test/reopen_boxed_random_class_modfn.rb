def call_mf(x)
  x.mf_test
end

r = [Random.new(1), 2][ARGV.size]

begin
  p [:before_mf, call_mf(r)]
rescue NoMethodError
  p [:before_mf, :no_method]
end

begin
  class Random
    def mf_test = 1
    module_function :mf_test
  end
rescue NoMethodError
  p [:class_modfn, :no_method]
end
