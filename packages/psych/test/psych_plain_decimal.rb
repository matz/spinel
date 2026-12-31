require "yaml"

src = <<~YAML
  - 0
  - 1
  - 999999999999999999
  - 1000000000000000000
  - 010
  - 08
  - 0x10
  - 1_000
  - 1,000
  - -20
  - +15
  - 3.5
  - 12:30
  - 42a
  - "123"
YAML
p YAML.safe_load(src)
p YAML.safe_load(src, strict_integer: true)
