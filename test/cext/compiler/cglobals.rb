require_relative "cglobals"
p $bridge_value
p CGlobals.exchange("from C")
p $bridge_value
$bridge_value = ["from Ruby"]
p CGlobals.exchange(nil)
p $bridge_value
