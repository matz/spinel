# `defined?` of a captured local answers "local-variable", which the literal the local holds does not.
# spinel: reject-subclass: block that captures outer locals
value = 1
Class.new { p defined?((value)) }
