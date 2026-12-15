# Generates Content/Data/equipment.csv: the items behind each equipment kit.
# share = part of the kit's cost; station items are counted (each adds a service point).
T = {
 "salon": [("Styling station","station",.40,"a chair, mirror and tools: one client at a time each"),("Shampoo bowls","quality",.15,"wash comfort; slow bowls make queues"),("Dryers and tools","quality",.15,"faster, better finishes"),("Reception and till","quality",.10,"check-in and payment"),("Waiting area","quality",.10,"comfort while people wait"),("Decor and lighting","quality",.10,"how the place feels")],
 "barber": [("Barber chair","station",.45,"one client at a time each"),("Clippers and tools","quality",.20,"cut quality and speed"),("Wash station","quality",.10,"hot towel and wash"),("Till","quality",.10,"payment"),("Decor","quality",.15,"the look regulars come back for")],
 "nails": [("Nail table","station",.40,"one client at a time each"),("Pedicure chairs","quality",.25,"spa services and comfort"),("Ventilation","quality",.15,"air quality; clients notice"),("UV lamps and tools","quality",.10,"finish quality"),("Decor","quality",.10,"how the place feels")],
 "tattoo": [("Tattoo station","station",.45,"one client at a time each"),("Sterilizer","quality",.20,"hygiene, inspectors check it"),("Machines and inks","quality",.20,"line quality"),("Decor","quality",.15,"portfolio wall and vibe")],
 "cafe": [("Espresso machine","station",.35,"each group head serves a queue"),("Grinders","quality",.15,"taste"),("Fridges and display","quality",.15,"food on show sells"),("Seating","quality",.15,"people stay and come back"),("Till","quality",.10,"payment speed"),("Decor","quality",.10,"the feel of the room")],
 "bakery": [("Oven deck","station",.40,"each deck bakes a batch"),("Mixers","quality",.20,"dough quality"),("Display cases","quality",.20,"what sells"),("Till","quality",.10,"payment"),("Decor","quality",.10,"shop front feel")],
 "pizzeria": [("Pizza oven","station",.40,"each oven bakes a line of orders"),("Prep tables","quality",.15,"speed"),("Fridges","quality",.15,"fresh toppings"),("Dining tables","quality",.20,"sit-down comfort"),("Till","quality",.10,"payment")],
 "pub": [("Bar taps","station",.35,"each tap line serves a queue"),("Kitchen","quality",.20,"food menu"),("Seating","quality",.20,"how long people stay"),("Sound and screens","quality",.15,"game nights"),("Till","quality",.10,"payment")],
 "icecream": [("Dipping cabinet","station",.40,"each cabinet serves a queue"),("Batch freezer","quality",.25,"taste and texture"),("Seating","quality",.15,"comfort"),("Till","quality",.10,"payment"),("Decor","quality",.10,"the fun factor")],
 "roastery": [("Roaster","station",.45,"each roaster runs batches"),("Grinders and packing","quality",.20,"freshness"),("Brew bar","quality",.20,"tasting draws people in"),("Till","quality",.15,"payment")],
 "brewery": [("Brew system","station",.45,"batches of beer"),("Fermenters","quality",.20,"beer quality"),("Taproom seating","quality",.20,"people stay"),("Till","quality",.15,"payment")],
 "catering": [("Kitchen line","station",.45,"each line handles events"),("Van fit-out","quality",.15,"food arrives hot"),("Serving gear","quality",.20,"presentation"),("Cold storage","quality",.20,"freshness")],
 "butcher": [("Cutting station","station",.35,"each block serves a queue"),("Display fridges","quality",.25,"what sells"),("Cold room","quality",.20,"freshness and waste"),("Slicers and grinders","quality",.10,"cuts on offer"),("Till","quality",.10,"payment")],
 "store": [("Checkout","station",.30,"each register serves a queue"),("Shelving","quality",.25,"how much you show"),("Fridges","quality",.25,"fresh and cold lines"),("Lighting","quality",.10,"looks clean"),("Security tags","quality",.10,"less shrink")],
 "liquor": [("Checkout","station",.30,"each register serves a queue"),("Shelving","quality",.25,"range on show"),("Cold room","quality",.25,"cold beer sells"),("Decor and lighting","quality",.20,"premium feel")],
 "florist": [("Work bench","station",.35,"each bench makes arrangements"),("Flower cooler","quality",.30,"freshness"),("Display","quality",.20,"walk-in sales"),("Till","quality",.15,"payment")],
 "petstore": [("Checkout","station",.30,"each register serves a queue"),("Shelving","quality",.25,"range"),("Grooming table","quality",.25,"services"),("Decor","quality",.20,"family feel")],
 "hardware": [("Checkout","station",.25,"each register serves a queue"),("Racking","quality",.35,"range on show"),("Key and paint machines","quality",.20,"services people need"),("Lighting and signs","quality",.20,"easy to find things")],
 "bookstore": [("Checkout","station",.30,"each register serves a queue"),("Shelving","quality",.30,"range"),("Reading nook","quality",.20,"people linger and buy"),("Decor","quality",.20,"the feel")],
 "bikeshop": [("Repair stand","station",.40,"each stand fixes a bike at a time"),("Tools","quality",.25,"repair quality"),("Display racks","quality",.20,"bike sales"),("Till","quality",.15,"payment")],
 "phonerepair": [("Repair bench","station",.40,"each bench fixes one device at a time"),("Micro tools","quality",.25,"repair quality"),("Parts storage","quality",.15,"same-day fixes"),("Counter and till","quality",.20,"trust at the counter")],
 "drycleaner": [("Press station","station",.35,"each press finishes garments"),("Cleaning machine","quality",.35,"cleaning quality"),("Conveyor","quality",.15,"fast pickup"),("Counter","quality",.15,"service")],
 "laundromat": [("Washer-dryer pair","station",.55,"each pair serves a customer"),("Folding tables","quality",.15,"comfort"),("Change and card machines","quality",.15,"easy payment"),("Seating and wifi","quality",.15,"people wait happily")],
 "carwash": [("Wash bay","station",.50,"each bay washes a car at a time"),("Pressure and foam gear","quality",.25,"shine"),("Vacuums","quality",.15,"interior extras"),("Pay station","quality",.10,"payment")],
 "autorepair": [("Lift bay","station",.45,"each lift holds a car"),("Diagnostic scanner","quality",.20,"finds faults right"),("Tools","quality",.20,"repair quality"),("Waiting room","quality",.15,"customer comfort")],
 "gym": [("Machine circuit","station",.40,"each circuit handles members at peak"),("Free weights","quality",.20,"serious lifters"),("Cardio","quality",.20,"most members use it"),("Changing rooms","quality",.20,"clean showers keep members")],
 "yoga": [("Studio room","station",.45,"each room runs a class"),("Mats and props","quality",.15,"class quality"),("Sound and lights","quality",.20,"the mood"),("Changing area","quality",.20,"comfort")],
 "daycare": [("Classroom","station",.45,"each room cares for a group"),("Play equipment","quality",.20,"parents look at this"),("Kitchen","quality",.15,"meals"),("Safety gear","quality",.20,"inspectors and parents check")],
 "vet": [("Exam room","station",.40,"each room sees a patient"),("Surgery kit","quality",.25,"what you can treat"),("Lab and x-ray","quality",.20,"diagnosis"),("Waiting room","quality",.15,"calm pets and owners")],
 "realestate": [("Agent desk","station",.40,"each desk handles clients"),("Computers and software","quality",.25,"listings and paperwork"),("Meeting room","quality",.20,"closing deals"),("Decor","quality",.15,"first impression")],
 "accounting": [("Accountant desk","station",.40,"each desk handles clients"),("Software","quality",.30,"speed and accuracy"),("Meeting room","quality",.15,"client trust"),("Decor","quality",.15,"first impression")],
 "printshop": [("Press","station",.45,"each press runs jobs"),("Finishing gear","quality",.25,"cutting, binding"),("Design station","quality",.15,"in-house design"),("Counter","quality",.15,"service")],
 "cleaning": [("Crew kit","station",.45,"each kit equips a crew"),("Machines","quality",.30,"deep-clean jobs"),("Supplies storage","quality",.10,"fewer trips"),("Office","quality",.15,"bookings")],
 "landscaping": [("Crew kit","station",.45,"each kit equips a crew"),("Mowers","quality",.25,"finish quality"),("Trailer gear","quality",.15,"bigger jobs"),("Office","quality",.15,"bookings")],
 "moving": [("Crew kit","station",.45,"dollies and straps for one crew"),("Packing gear","quality",.20,"fewer breakages"),("Storage racks","quality",.20,"storage jobs"),("Office","quality",.15,"bookings")],
}
import csv,sys
out=open(sys.argv[1],"w",newline="")
out.write("# Items behind each equipment kit. share = part of the kit price. station items are counted: each one is a service point.\n")
w=csv.writer(out); w.writerow(["type","name","role","share","note"])
for t,items in T.items():
    assert abs(sum(i[2] for i in items)-1)<1e-6,t
    assert sum(1 for i in items if i[1]=="station")==1,t
    for n,r,s,note in items: w.writerow([t,n,r,s,note])
