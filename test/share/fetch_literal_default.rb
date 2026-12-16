h = {"key" => +"value"}
events = []
p h.fetch("key", ("fallback"))
p h.fetch("key", (events << :hit; "fallback"))
p h.fetch("missing", (events << :miss; "fallback"))
p events
