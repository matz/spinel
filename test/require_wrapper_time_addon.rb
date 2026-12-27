# require "time" and "yaml" named at the call of a wrapper: their parts that load only where the program uses them load too
def load_it(name) = require(name)
load_it("time")
p Time.strptime("2026-12-01", "%Y-%m-%d").month
p Time.parse("2026-12-24 10:00:00 UTC").day
load_it("yaml")
p YAML.parse("a: 1").class
p load_it("yaml"), load_it("time")
