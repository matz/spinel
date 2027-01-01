# A computed send keeps the builtin methods the program calls when the
# program's own methods are many: they filled the list of its names, and an
# Array's `map` was a NoMethodError.
class Big
  def own0 = 0; def own1 = 1; def own2 = 2; def own3 = 3; def own4 = 4; def own5 = 5; def own6 = 6; def own7 = 7; def own8 = 8; def own9 = 9
  def own10 = 10; def own11 = 11; def own12 = 12; def own13 = 13; def own14 = 14; def own15 = 15; def own16 = 16; def own17 = 17; def own18 = 18; def own19 = 19
  def own20 = 20; def own21 = 21; def own22 = 22; def own23 = 23; def own24 = 24; def own25 = 25; def own26 = 26; def own27 = 27; def own28 = 28; def own29 = 29
  def own30 = 30; def own31 = 31; def own32 = 32; def own33 = 33; def own34 = 34; def own35 = 35; def own36 = 36; def own37 = 37; def own38 = 38; def own39 = 39
  def own40 = 40; def own41 = 41; def own42 = 42; def own43 = 43; def own44 = 44; def own45 = 45; def own46 = 46; def own47 = 47; def own48 = 48; def own49 = 49
  def own50 = 50; def own51 = 51; def own52 = 52; def own53 = 53; def own54 = 54; def own55 = 55; def own56 = 56; def own57 = 57; def own58 = 58; def own59 = 59
  def own60 = 60; def own61 = 61; def own62 = 62; def own63 = 63; def own64 = 64; def own65 = 65; def own66 = 66; def own67 = 67; def own68 = 68; def own69 = 69
  def own70 = 70; def own71 = 71; def own72 = 72; def own73 = 73; def own74 = 74; def own75 = 75; def own76 = 76; def own77 = 77; def own78 = 78; def own79 = 79
  def own80 = 80; def own81 = 81; def own82 = 82; def own83 = 83; def own84 = 84; def own85 = 85; def own86 = 86; def own87 = 87; def own88 = 88; def own89 = 89
  def own90 = 90; def own91 = 91; def own92 = 92; def own93 = 93; def own94 = 94; def own95 = 95; def own96 = 96; def own97 = 97; def own98 = 98; def own99 = 99
  def own100 = 100; def own101 = 101; def own102 = 102; def own103 = 103; def own104 = 104; def own105 = 105; def own106 = 106; def own107 = 107; def own108 = 108; def own109 = 109
  def own110 = 110; def own111 = 111; def own112 = 112; def own113 = 113; def own114 = 114; def own115 = 115; def own116 = 116; def own117 = 117; def own118 = 118; def own119 = 119
  def own120 = 120; def own121 = 121; def own122 = 122; def own123 = 123; def own124 = 124; def own125 = 125; def own126 = 126; def own127 = 127; def own128 = 128; def own129 = 129
  def own130 = 130; def own131 = 131; def own132 = 132; def own133 = 133; def own134 = 134; def own135 = 135; def own136 = 136; def own137 = 137; def own138 = 138; def own139 = 139
  def own140 = 140; def own141 = 141; def own142 = 142; def own143 = 143; def own144 = 144; def own145 = 145; def own146 = 146; def own147 = 147; def own148 = 148; def own149 = 149
  def own150 = 150; def own151 = 151; def own152 = 152; def own153 = 153; def own154 = 154; def own155 = 155; def own156 = 156; def own157 = 157; def own158 = 158; def own159 = 159
  def own160 = 160; def own161 = 161; def own162 = 162; def own163 = 163; def own164 = 164; def own165 = 165; def own166 = 166; def own167 = 167; def own168 = 168; def own169 = 169
  def own170 = 170; def own171 = 171; def own172 = 172; def own173 = 173; def own174 = 174; def own175 = 175; def own176 = 176; def own177 = 177; def own178 = 178; def own179 = 179
  def own180 = 180; def own181 = 181; def own182 = 182; def own183 = 183; def own184 = 184; def own185 = 185; def own186 = 186; def own187 = 187; def own188 = 188; def own189 = 189
  def own190 = 190; def own191 = 191; def own192 = 192; def own193 = 193; def own194 = 194; def own195 = 195; def own196 = 196; def own197 = 197; def own198 = 198; def own199 = 199
  def own200 = 200; def own201 = 201; def own202 = 202; def own203 = 203; def own204 = 204; def own205 = 205; def own206 = 206; def own207 = 207; def own208 = 208; def own209 = 209
  def own210 = 210; def own211 = 211; def own212 = 212; def own213 = 213; def own214 = 214; def own215 = 215; def own216 = 216; def own217 = 217; def own218 = 218; def own219 = 219
  def own220 = 220; def own221 = 221; def own222 = 222; def own223 = 223; def own224 = 224; def own225 = 225; def own226 = 226; def own227 = 227; def own228 = 228; def own229 = 229
  def own230 = 230; def own231 = 231; def own232 = 232; def own233 = 233; def own234 = 234; def own235 = 235; def own236 = 236; def own237 = 237; def own238 = 238; def own239 = 239
  def own240 = 240; def own241 = 241; def own242 = 242; def own243 = 243; def own244 = 244; def own245 = 245; def own246 = 246; def own247 = 247; def own248 = 248; def own249 = 249
  def own250 = 250; def own251 = 251; def own252 = 252; def own253 = 253; def own254 = 254; def own255 = 255; def own256 = 256; def own257 = 257; def own258 = 258; def own259 = 259
  def own260 = 260; def own261 = 261; def own262 = 262; def own263 = 263; def own264 = 264; def own265 = 265; def own266 = 266; def own267 = 267; def own268 = 268; def own269 = 269
  def own270 = 270; def own271 = 271; def own272 = 272; def own273 = 273; def own274 = 274; def own275 = 275; def own276 = 276; def own277 = 277; def own278 = 278; def own279 = 279
  def own280 = 280; def own281 = 281; def own282 = 282; def own283 = 283; def own284 = 284; def own285 = 285; def own286 = 286; def own287 = 287; def own288 = 288; def own289 = 289
  def own290 = 290; def own291 = 291; def own292 = 292; def own293 = 293; def own294 = 294; def own295 = 295; def own296 = 296; def own297 = 297; def own298 = 298; def own299 = 299
  def own300 = 300; def own301 = 301; def own302 = 302; def own303 = 303; def own304 = 304; def own305 = 305; def own306 = 306; def own307 = 307; def own308 = 308; def own309 = 309
  def own310 = 310; def own311 = 311; def own312 = 312; def own313 = 313; def own314 = 314; def own315 = 315; def own316 = 316; def own317 = 317; def own318 = 318; def own319 = 319
  def own320 = 320; def own321 = 321; def own322 = 322; def own323 = 323; def own324 = 324; def own325 = 325; def own326 = 326; def own327 = 327; def own328 = 328; def own329 = 329
  def own330 = 330; def own331 = 331; def own332 = 332; def own333 = 333; def own334 = 334; def own335 = 335; def own336 = 336; def own337 = 337; def own338 = 338; def own339 = 339
  def own340 = 340; def own341 = 341; def own342 = 342; def own343 = 343; def own344 = 344; def own345 = 345; def own346 = 346; def own347 = 347; def own348 = 348; def own349 = 349
  def own350 = 350; def own351 = 351; def own352 = 352; def own353 = 353; def own354 = 354; def own355 = 355; def own356 = 356; def own357 = 357; def own358 = 358; def own359 = 359
  def own360 = 360; def own361 = 361; def own362 = 362; def own363 = 363; def own364 = 364; def own365 = 365; def own366 = 366; def own367 = 367; def own368 = 368; def own369 = 369
  def own370 = 370; def own371 = 371; def own372 = 372; def own373 = 373; def own374 = 374; def own375 = 375; def own376 = 376; def own377 = 377; def own378 = 378; def own379 = 379
  def own380 = 380; def own381 = 381; def own382 = 382; def own383 = 383; def own384 = 384; def own385 = 385; def own386 = 386; def own387 = 387; def own388 = 388; def own389 = 389
  def own390 = 390; def own391 = 391; def own392 = 392; def own393 = 393; def own394 = 394; def own395 = 395; def own396 = 396; def own397 = 397; def own398 = 398; def own399 = 399
  def own400 = 400; def own401 = 401; def own402 = 402; def own403 = 403; def own404 = 404; def own405 = 405; def own406 = 406; def own407 = 407; def own408 = 408; def own409 = 409
  def own410 = 410; def own411 = 411; def own412 = 412; def own413 = 413; def own414 = 414; def own415 = 415; def own416 = 416; def own417 = 417; def own418 = 418; def own419 = 419
  def own420 = 420; def own421 = 421; def own422 = 422; def own423 = 423; def own424 = 424; def own425 = 425; def own426 = 426; def own427 = 427; def own428 = 428; def own429 = 429
  def own430 = 430; def own431 = 431; def own432 = 432; def own433 = 433; def own434 = 434; def own435 = 435; def own436 = 436; def own437 = 437; def own438 = 438; def own439 = 439
  def own440 = 440; def own441 = 441; def own442 = 442; def own443 = 443; def own444 = 444; def own445 = 445; def own446 = 446; def own447 = 447; def own448 = 448; def own449 = 449
  def own450 = 450; def own451 = 451; def own452 = 452; def own453 = 453; def own454 = 454; def own455 = 455; def own456 = 456; def own457 = 457; def own458 = 458; def own459 = 459
  def own460 = 460; def own461 = 461; def own462 = 462; def own463 = 463; def own464 = 464; def own465 = 465; def own466 = 466; def own467 = 467; def own468 = 468; def own469 = 469
  def own470 = 470; def own471 = 471; def own472 = 472; def own473 = 473; def own474 = 474; def own475 = 475; def own476 = 476; def own477 = 477; def own478 = 478; def own479 = 479
  def own480 = 480; def own481 = 481; def own482 = 482; def own483 = 483; def own484 = 484; def own485 = 485; def own486 = 486; def own487 = 487; def own488 = 488; def own489 = 489
  def own490 = 490; def own491 = 491; def own492 = 492; def own493 = 493; def own494 = 494; def own495 = 495; def own496 = 496; def own497 = 497; def own498 = 498; def own499 = 499
  def own500 = 500; def own501 = 501; def own502 = 502; def own503 = 503; def own504 = 504; def own505 = 505; def own506 = 506; def own507 = 507; def own508 = 508; def own509 = 509
  def own510 = 510; def own511 = 511; def own512 = 512; def own513 = 513; def own514 = 514; def own515 = 515; def own516 = 516; def own517 = 517; def own518 = 518; def own519 = 519
  def own520 = 520; def own521 = 521; def own522 = 522; def own523 = 523; def own524 = 524; def own525 = 525; def own526 = 526; def own527 = 527; def own528 = 528; def own529 = 529
  def own530 = 530; def own531 = 531; def own532 = 532; def own533 = 533; def own534 = 534; def own535 = 535; def own536 = 536; def own537 = 537; def own538 = 538; def own539 = 539
  def own540 = 540; def own541 = 541; def own542 = 542; def own543 = 543; def own544 = 544; def own545 = 545; def own546 = 546; def own547 = 547; def own548 = 548; def own549 = 549
  def own550 = 550; def own551 = 551; def own552 = 552; def own553 = 553; def own554 = 554; def own555 = 555; def own556 = 556; def own557 = 557; def own558 = 558; def own559 = 559
  def own560 = 560; def own561 = 561; def own562 = 562; def own563 = 563; def own564 = 564; def own565 = 565; def own566 = 566; def own567 = 567; def own568 = 568; def own569 = 569
  def own570 = 570; def own571 = 571; def own572 = 572; def own573 = 573; def own574 = 574; def own575 = 575; def own576 = 576; def own577 = 577; def own578 = 578; def own579 = 579
  def own580 = 580; def own581 = 581; def own582 = 582; def own583 = 583; def own584 = 584; def own585 = 585; def own586 = 586; def own587 = 587; def own588 = 588; def own589 = 589
  def own590 = 590; def own591 = 591; def own592 = 592; def own593 = 593; def own594 = 594; def own595 = 595; def own596 = 596; def own597 = 597; def own598 = 598; def own599 = 599
end
def forward(t, name, *a, **kw, &b) = t.__send__(name, *a, **kw, &b)
def plain(t, name) = t.__send__(name)
def with_block(t, name, &b) = t.__send__(name, &b)

big = Big.new
list = [3, 4, 5]
names = %w[own7 own599 map select any? reject last].map(&:to_sym)
p forward(big, names[0]), plain(big, names[1])
p forward(list, names[2]) { |x| x + 1 }
p forward(list, names[3]) { |x| x > 3 }
p forward(list, names[4]) { |x| x > 4 }
p forward(list, names[4])
p with_block(list, names[5]) { |x| x > 4 }
# a name no literal spells, of a method the program calls
p plain(list, %w[l a s t].join.to_sym)
begin
  forward(list, names[0])
rescue NoMethodError => e
  puts e.message
end
p [1, 2].select { |x| x > 1 }, [1].any?, [1].reject { |x| x > 1 }, [1, 2].last
