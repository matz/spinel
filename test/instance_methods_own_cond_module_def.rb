# A module's def behind a condition in its own body is the module's: its
# includer's own list does not name it, whether the condition holds or not.
module RunM; z = ARGV.empty? && (def ran = 1); end
class RunK; include RunM; end
p RunK.instance_methods(false), RunK.new.ran, RunK.public_method_defined?(:ran)

module SkipM; z = !ARGV.empty? && (def skipped = 1); end
class SkipK; include SkipM; def own = 0; end
p SkipK.instance_methods(false)
p((SkipK.new.skipped rescue $!.class))

# ...and a class's own def there is its own
class OwnK; z = ARGV.empty? && (def listed = 1); end
p OwnK.instance_methods(false), OwnK.new.listed
