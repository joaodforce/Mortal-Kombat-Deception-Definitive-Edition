// The row of shortcuts above the home screen while the game's icon is chosen in the top row. Each opens the game with an
// address such as mkdeception://chess, which src/shortcut.c understands. The pictures come from pictures.swift.
#import <Security/Security.h>
#import <TVServices/TVServices.h>

@interface ContentProvider : TVTopShelfContentProvider
@end

@implementation ContentProvider
- (void)loadTopShelfContentWithCompletionHandler:(void (^)(id<TVTopShelfContent>))done {
    /* turned off in the game's options, see src/topshelf.m: the system then shows the app's wide picture */
    NSDictionary* hidden = @{(id)kSecClass: (id)kSecClassGenericPassword, (id)kSecAttrService: @"top shelf", (id)kSecAttrAccount: @"hidden"};
    if (SecItemCopyMatching((CFDictionaryRef)hidden, NULL) == errSecSuccess) { done(nil); return; }
    NSArray<NSArray<NSString*>*>* parts = @[@[@"arcade", @"Arcade"], @[@"versus", @"Versus"], @[@"konquest", @"Konquest"], @[@"chess", @"Chess Kombat"], @[@"puzzle", @"Puzzle Kombat"], @[@"krypt", @"The Krypt"]];
    NSMutableArray<TVTopShelfSectionedItem*>* items = [NSMutableArray array];
    for (NSArray<NSString*>* p in parts) {
        TVTopShelfSectionedItem* item = [[TVTopShelfSectionedItem alloc] initWithIdentifier:p[0]];
        NSURL* picture = [NSBundle.mainBundle URLForResource:p[0] withExtension:@"jpg"];
        TVTopShelfAction* open = [[TVTopShelfAction alloc] initWithURL:[NSURL URLWithString:[@"mkdeception://" stringByAppendingString:p[0]]]];
        item.title = p[1]; item.imageShape = TVTopShelfSectionedItemImageShapeHDTV;
        [item setImageURL:picture forTraits:TVTopShelfItemImageTraitScreenScale1x | TVTopShelfItemImageTraitScreenScale2x];
        item.displayAction = open; item.playAction = open;
        [items addObject:item];
    }
    TVTopShelfItemCollection* row = [[TVTopShelfItemCollection alloc] initWithItems:items];
    done([[TVTopShelfSectionedContent alloc] initWithSections:@[row]]);
}
@end
