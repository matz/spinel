# logq

logq is an access log analyzer. A user asks a question in a file of plain
Ruby, and logq reads that file at each run:

- Spinel compiles the heavy part (`lib/logq.rb`). That part reads the log
  into columns, and does each loop over the rows.
- The interpreter runs the main (`bin/logq.rb`), the DSL (`dsl.rb`) and
  the query (`queries/*.rb`). You change a query, and you do not build
  again.

Each file is plain Ruby. No file uses an API of Fluxpinel, and CRuby runs
the same files.

## Files

```
examples/logq/
├── spin.toml               native_root = "lib/logq.rb"
├── bin/logq.rb             the main: the interpreter runs it
├── lib/logq.rb             the native part: spinel compiles it
├── dsl.rb                  the DSL: the interpreter runs it
├── gen.rb                  writes a sample log
└── queries/
    ├── errors.rb           a query of a user
    └── per_row_block.rb    the same kind of query, with a block for each row
```

| File | Who writes it | Where it is | A change needs |
|---|---|---|---|
| `lib/logq.rb` | the author of logq | in the executable, as native code | a build |
| `bin/logq.rb`, `dsl.rb` | the author of logq | in the executable, as Ruby | a build |
| `queries/*.rb` | a user of logq | on the machine of the user | no build |

## A query

```ruby
report "slow 5xx" do
  where_status(500..599).slower_than(1.0).top(5, by: :duration)
end

report "POST by path" do
  where_verb("POST").count_by_path
end
```

No class defines `where_status` or `count_by_path`. `method_missing` in
`dsl.rb` reads the name, and `define_method` adds the method on its first
call. `instance_eval` runs the block of a report on a `Query`.

Each step of a query calls one method of the native part, for example
`Logq.where(sel, "status", 500..599)`. The method loops over the rows in
native code. Thus the work of the interpreter grows with the number of
steps, not with the number of rows.

A block for each row (`queries/per_row_block.rb`) also works. Then the
native code calls the interpreter once for each row, and the query is
slower.

## Build and run

Run these commands in `examples/logq`. With no install, `xpin` is
`build/xpin` of the top directory of Fluxpinel:

```sh
xpin build --executables
ruby gen.rb 1000000 > access.log
build/xpin/bin/logq access.log queries/errors.rb
```

- `native_root` of `spin.toml` names `lib/logq.rb`, the file where the
  native part starts.
- `bin/logq.rb` is the program. The executable has the name of that file.
- The executable needs no other file of the project. Copy it to another
  directory, and give it a log and a query.
- `lib/logq.rb` types the parameters of its methods with inline RBS
  (`#: (Array[Integer], String, untyped) -> Array[Integer]`). A selection
  thus crosses as an Array of Integer, with no copy.

While you write logq, use `xpin run`. It runs the binary of the project
when the binary is up to date, and the interpreter when it is not:

```sh
xpin run -- access.log queries/errors.rb
```

## Run under CRuby

```sh
ruby bin/logq.rb access.log queries/errors.rb
```

The output is the same as the output of the executable.

## The time

On a log of one million lines, with `errors.rb`:

| | Time |
|---|---|
| the executable | 1.37 s |
| CRuby 4.0.10 | 2.54 s |
| CRuby 4.0.10 with YJIT | 2.34 s |

`per_row_block.rb` takes 3.23 s in the executable and 2.49 s in CRuby:
a call from native code to the interpreter for each row costs more than
the loop gains.
