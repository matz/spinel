# A method_missing under a run-time condition whose body calls super is no
# dispatcher but the load record's: the lists, the presence tests and a
# call answer it by whether its def ran.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?

class R
  if $on
    def method_missing(n, *a) = n == :zz ? [:rmm, a] : super
  end
end
r = R.new
p R.instance_methods(false), R.public_instance_methods(false)
p R.method_defined?(:method_missing), R.public_method_defined?(:method_missing), R.private_method_defined?(:method_missing)
p r.respond_to?(:method_missing), [r, nil].map { |x| x.respond_to?(:method_missing) }
p r.zz, r.zz(1, 2), [r].map { |x| x.zz(3) }
p((r.yy rescue $!.message))
