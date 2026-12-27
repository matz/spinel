# A require of a computed path that may load either file first leaves their
# order unknown. The one def of the method above the alias's class stands in
# its class's one body, or in that of a module the body includes, which has
# run where the subclass's header names it. A load after the def, or another
# class's method_added hook, does not come between.
def aild_load(path) = require(path)
aild_load(ARGV[0]) if ARGV[0]
require_relative "alias_inherited_lone_def_load_order/base"
require_relative "alias_inherited_lone_def_load_order/sub"
require_relative "alias_inherited_lone_def_load_order/below"

p AildSub.new.react, AildBase.new.react, AildSub.kind, AildBase.kind
p AildBeside.new.react, AildBelow.new.react, AildBelow.new.deny, AildBelow.kind
p AildSub.new.secure?, AildBelow.new.secure?
p AildAfter.new.react, AildWatch.seen, AildBase.filter.call(:one)
