# A guide for the author of an app

This guide tells how to write an app that has native speed and dynamic
Ruby in one binary. Each rule comes from a limit that a real gem or a
test program showed. `docs/design.md` has the mechanism (section
3.3.22).

## 1. The idea

- Run the app on the interpreter while you write it (`spinel run`).
  Build a binary when you distribute it. The two give the result of
  CRuby.
- In the binary, spinel compiles the app to native code. The
  interpreter runs only the places that spinel does not compile.
- A place of the interpreter has the speed of the interpreter. Put the
  heavy work in the code that spinel compiles.
- The build is correct with no setting. The rules of this guide make
  the part of the interpreter smaller.

## 2. Read what the build tells

Use this command to build the binary:

```
xpin compile --select app.rb -o app
```

Add `--dry-run` to see the same lines with no binary.

The build tells one of these results:

- `spinel compiles app.rb, and the binary has no interpreter`: all of
  the app is native code.
- `FILE:LINE: the interpreter runs the ...`, then
  `built app with the interpreter for those N places`: the interpreter
  runs the named places only.
- `the interpreter runs all of the program: REASON`: the build found a
  place that it cannot give to the interpreter alone. The reason has
  the file and the line. The binary is correct and has the speed of
  the interpreter.

Look at the reason. Find the rule of section 3 that applies. Change the
line, and build again.

## 3. The rules

### 3.1 Keep the dynamic code in a thin layer

- **Rule.** Put `eval`, `define_method` and `load` in a small part of
  the app. Keep them out of the classes that do the heavy work.
- **Reason.** A class with no dynamic code compiles to native code.
  The interpreter then runs only the thin layer.
- **Example.** `examples/logq` has this form, in the build where the
  author names the native part (`README.md`, "An example of step 3").
  The interpreter runs `dsl.rb` and the files of the user. spinel
  compiles `lib/logq.rb`, which reads the log.

### 3.2 Write a `load` on one line, with one argument

- **Rule.** Write a `load` of a path of run time as `load(path)`.
- **Reason.** The build gives this form to the interpreter. It leaves
  these forms, and the interpreter then runs all of the app:
  - a `load` with a second argument
  - a `load` with a splat or a block
  - a `load` on more than one line

### 3.3 Keep a `define_method` apart from the locals around it

A `define_method` with a name of run time goes to the interpreter:

```ruby
names.each do |name|
  define_method("#{name}_at") { name }
end
```

- **Rule.** Do not write a local of the place in the block of the
  `define_method`. Do not write that local after the call.
- **Reason.** The interpreter gets the value of each local at the call.
  A write does not go back to the compiled part, so the build leaves
  such a place.
- **Rule.** Give the `define_method` a block of its own. The build
  leaves a call with `&blk`.
- **Rule.** Call such a method only from code that the interpreter
  runs.
- **Reason.** The interpreter alone has the method. In compiled code, a
  call raises `NoMethodError`, and `respond_to?` answers false. The
  build tells this limit on the line of the place.
- **Rule.** In compiled code of the same class, call such a method with
  `send(name, *args)` on one line:
  - Give the name as a local variable.
  - Give the `send` no block and no keywords.
  - Do not use `public_send`.
- **Reason.** The build makes such a `send` ask the interpreter first.
  The interpreter calls the method when it defined the method. The
  compiled `send` calls any other method, as before. The build tells
  each `send` that it leaves, with the reason.

A class that makes its methods in `method_missing` is one such case:

```ruby
class Query
  def method_missing(name, *args)
    return super unless name.match?(/\Awhere_\w+\z/)
    self.class.define_method(name) { |cond| filter(name, cond) }
    send(name, *args)
  end
end
```

### 3.4 Write the path of an `autoload` as a string literal

- **Rule.** Write `autoload :Name, "lib/name"` with a literal path.
- **Reason.** spinel resolves a literal path when it compiles. The file
  is then native code.
- **Rule.** In your own files, do not make the path at run time. The
  build looks for such a line in the files of the gems only.

Some gems make the path at run time, and you cannot change them. The
unicode-emoji gem does so (`lib/unicode/emoji.rb`, line 61). The
interpreter loads such a file.

- **Rule.** For a gem of your own, put only constants with a plain
  value in such a file. A Regexp and a String are plain values.
- **Reason.** Compiled code reads such a constant from the interpreter.
  It does not use a class or a module that the interpreter loads. When
  compiled code reads such a class, the interpreter runs all of the
  app.

### 3.5 Write one refused place on a line

- **Rule.** Do not write two calls of the same name on a line that has
  a refused place. Two calls of `load` on one line are an example.
- **Reason.** spinel tells the line of a refused place, and not the
  column. The build changes a line that has one such node only. For
  the other lines it tells `FILE:LINE has 2 calls of load, and spinel
  does not tell which one it refuses`.

### 3.6 Do not use `eval` in an app that needs speed

- **Rule.** Write the app with no call of `eval`, when the speed of
  the whole app is important.
- **Reason.** The build has no rule that gives an `eval` alone to the
  interpreter. The interpreter runs all of an app that has one. For an
  `eval` in a method, the build tells `no rule for FILE:LINE: eval is
  not supported`. For an `eval` at the top level, the build tells `no
  rule for FILE:LINE: unsupported eval of a runtime string`.
- One `eval` in the compiled code has this effect, also in a method
  that the app does not call.
- A file that the app reads with `load` can use `eval`. The
  interpreter runs such a file in each case.

### 3.7 Keep a public method free of code that spinel refuses

The interpreter can call each public method of the compiled classes.
spinel thus compiles each public method, also a method that the app
does not call. One refused method then puts all of the app in the
interpreter.

The terminal-table gem shows the case. The app does not call
`Style.defaults=` (`lib/terminal-table/style.rb`, line 276), and spinel
refuses its body.

- **Rule.** In your own classes, keep refused code out of a public
  method.
- **Rule.** For a gem, name the classes that the interpreter calls:

  ```
  xpin compile --select --ext-class Unicode::Emoji app.rb -o app
  ```

- **Reason.** spinel then compiles the public methods of the named
  classes, and only the called methods of the other classes.
- The build tells the candidate classes when the option helps:
  `--ext-class LIST names the classes around the places for the
  interpreter`.
- The option is not mandatory. With no option, the binary is correct.

### 3.8 Do not call a class out of the list from the interpreter

This rule applies only when you give `--ext-class`.

- **Rule.** In a place of the interpreter, call only the methods of the
  named classes.
- **Reason.** The interpreter does not see the methods of the other
  compiled classes. For such a class:
  - a call of a method raises `NoMethodError`
  - `Other.new` raises `NotImplementedError`
  - `respond_to?` answers false

### 3.9 Install the gems where the binary runs

- **Rule.** Install the gems on the machine that runs the binary, at
  the same path as on the build machine.
- **Reason.** The binary does not contain a file that a gem reads from
  its own directory (`__dir__`). It also does not contain a file of an
  `autoload` with a path of run time. The compiled part reads the two
  from the gem directory of the build machine.
- The build tells such a place:
  `the compiled part reads such a path as a path of this machine`.
- The unicode-display_width gem and the unicode-emoji gem read their
  data so.

### 3.10 Set a limit for the garbage when the app holds much data

- **Rule.** Set the environment variable `SPINEL_GC_HEADROOM_KB` when
  the app holds much data and then makes many short-lived objects.
- **Reason.** After a collection, the next collection starts when the
  app has allocated as many bytes again as the bytes that stay in use.
  An app that holds 300 MB of data can hold 300 MB of garbage before
  the next collection.
- The value is the limit of such garbage, in KB. A small value gives
  a small memory size and more collections, thus a longer run time.
- The limit applies to the compiled part and to the interpreter part.
- Example: the `logq` example reads one million rows into an Array.
  A query with a block then makes one Hash for each row. With the
  interpreter, the peak memory is 912 MB with no limit, and 392 MB
  with `SPINEL_GC_HEADROOM_KB=32768`. The run time is 6.2 seconds and
  6.9 seconds.
- A second way is to make fewer objects in the loop over the data.

### 3.11 Read a setting of the run time in code that the interpreter runs

- **Rule.** When a class gets a method from its singleton class at run
  time, call that method only in a file that the app loads.
- **Reason.** The build gives a call on `singleton_class` to the
  interpreter, and the interpreter alone has the new method. The
  compiled part does not find it, and the call there raises
  `NoMethodError`.
- Example: `set :title, "My Blog"` of the `spinatra` example defines
  `title` on the singleton class of the app. A route in the file that
  the app loads reads it with `settings.title`.

### 3.12 Store a value of its kind in a Hash of the compiled part

- **Rule.** In a file that the app loads, store in a Hash that the
  compiled part made only a key and a value of its kinds. For each
  other change of such a Hash, call a method of the compiled part.
- **Reason.** The compiled part keeps such a Hash in a typed form, with
  one kind of key and one kind of value. The interpreter stores a pair
  of those kinds with `[]=` or `store`. A pair of another kind raises
  `TypeError`. A `nil` is a value of another kind for a Hash of String
  values. Each other method that changes the Hash (`delete`, `merge!`)
  ends the process, and a `rescue` does not catch it.
- A read of such a Hash in the loaded file takes a copy of all its
  entries. Do not read it for each row of a large input, as
  `counts[key] += 1` does.
- Example: in the `spinatra` example, the Hash of the headers has
  String keys and String values. A loaded file stores
  `headers["x-posts"] = "3"`. With the Integer `3`, it gets `TypeError`.

### 3.13 Call a method of a module of the run time in code that the interpreter runs

- **Rule.** When a method body includes or prepends a module that its
  caller gives, call the methods of that module only in a file that the
  app loads.
- **Reason.** The build gives such an `include` or `prepend` to the
  interpreter, and the interpreter alone has the module among the
  ancestors of the class. The compiled part does not find its methods,
  and a call there raises `NoMethodError`.
- **No error tells these cases.** In the compiled part, a method of the
  class runs in place of a method of the module with the same name. A
  prepended method does not run there. `is_a?`, `include?`,
  `respond_to?`, `ancestors` and `case` with `when` answer with no
  module there.
- Do not pass a builtin module such as `Comparable` in this way. Write
  `include Comparable` in the class body.
- Example: `def self.helpers(*mods) = include(*mods)` in the compiled
  part, and `Page.helpers(Emphasis)` in a file that the app loads. A
  route in that file calls a method of `Emphasis`.

### 3.14 Give a loaded file its own instance variables

- **Rule.** In a file that the app loads, give a variable that the
  compiled class names a value of the class that the compiled part
  gives it. For each other value, use a variable that the compiled
  class does not name.
- **Reason.** A variable that the compiled class names is a field of a
  C type in the object. The interpreter writes the field when the value
  fits that type. The interpreter keeps a variable with any other name
  on the object.
- **A value that does not fit raises `TypeError`.** The write has no
  conversion. Many variables, such as one with an Integer, take each
  value.
  - An Integer does not go to a Float variable (`@ratio = 2`). Write
    `@ratio = 2.0`.
  - nil does not go to a String variable or to a variable that holds
    an object.
- **A write of these raises `NotImplementedError`:**
  - a variable that holds an Array or a Hash. Change the Array or the
    Hash itself (`@headers["x-a"] = "1"`).
  - a variable that `initialize` does not always set, while the object
    does not have it yet. The write can raise.
- **No error tells these cases.** The compiled part does not see a
  variable that a loaded file has set. These places of the compiled
  part answer with no such variable:
  - `instance_variables`, `instance_variable_get` and
    `instance_variable_defined?`
  - `inspect`
  - a copy of the object by `dup`, by `clone` or through Marshal
- In a loaded file, `instance_variables` lists the variable, and `dup`
  and `clone` keep it.
- Do not copy the object in the compiled part after a loaded file has
  set a variable. An app that makes a copy of itself for each request
  (`dup.call(env)`) loses the variables of the copy.
- Example: in the `spinatra` example, a helper of the app has a memo,
  `def user = @user ||= find_user`. The compiled class has `@status`,
  and a block of the app writes `@status = 404`.

### 3.15 Make the ERB where the app gives it the binding

An ERB with a `binding` goes to the interpreter, and the rest of the
app stays compiled code:

```ruby
def render(path)
  ERB.new(File.read(path), trim_mode: "-").result(binding)
end
```

- **Rule.** Write `ERB.new(...)` and `.result(binding)` (or
  `.run(binding)`) in one expression, on one line. Give `ERB.new` the
  template, and only the keywords `trim_mode: "-"`, `trim_mode: nil`
  and `eoutvar:`. For a method of a class, write `def self.render`.
  The build leaves a place in the body of `class << self`.
- **Reason.** The compiled part makes the Ruby source of the template,
  and the interpreter runs one `eval` of that source. The build must
  see in the text of the file that the receiver is a new ERB. The erb
  package of spinel has no other `trim_mode`. For any other form, the
  interpreter runs all of the app, and the build tells the reason.
- **Rule.** In the template, read the locals and the instance
  variables, and call the public methods of the class. Keep a helper
  that a template calls public.
- **Reason.** The template gets copies of the locals of the place. It
  does not have the rest of the frame of the method:
  - A write of a local in the template does not go back to the method.
  - `return` and a class variable raise an error.
  - A call of a private method raises `NoMethodError` in an app that
    has not run a `load` of a file.
  - A global variable of the app is `nil`, and so is `__method__`.
  - A write of an instance variable that the compiled class has raises
    for a value that does not fit the field (section 3.14).
- The build tells these limits on the line of each such place.

### 3.16 Require `stringio` and `strscan` in a loaded file that uses them

- **Rule.** In a file that the app loads, write `require "stringio"`
  before a use of StringIO, and `require "strscan"` before a use of
  StringScanner. Write it also when the compiled part has the same
  `require`.
- **Reason.** The interpreter does not know the packages that the
  compiled part requires. StringIO and StringScanner are each a class
  in C of a package. Until a `require` runs in the interpreter, such a
  class has no methods there:
  - `StringIO.new` raises `NotImplementedError`.
  - A call with no block on an instance that the compiled part made
    raises `NoMethodError`.
- After the `require`, the two parts use one class, and an instance of
  the class from one part works in the other.
- Do not do this for a package in Ruby that the compiled part
  requires, such as `uri`. `URI.parse` works in a loaded file with no
  `require`. There, write `URI.parse(base).merge(path)` in place of
  `URI.join` (matz/spinel#22041), and `URI.parse(text)` in place of
  `URI(text)`. After a `require "uri"` there, a method that writes nil
  to a String variable of a URI raises `TypeError` (`URI.join`,
  `merge`, `+`).
