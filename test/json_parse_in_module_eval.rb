require "json"

# A method's JSON.module_eval gives the module its own versions of json's methods: calls before the method ran take json's,
# calls after it the new ones.
def later
  JSON.module_eval do
    def self.generate(*a) = "generated #{a.size}"
    def self.parse(text, *a) = "parsed #{text}"
    def self.pretty_generate(*a) = "pretty"
  end
end

def all
  p JSON.generate([1, {"a" => nil}])
  puts JSON.pretty_generate([1])
  p JSON.parse("[1, {\"a\": null}]")
  p [1].to_json
end

all
later
all
