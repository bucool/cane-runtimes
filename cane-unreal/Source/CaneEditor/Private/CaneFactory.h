#pragma once

#include "CoreMinimal.h"
#include "Factories/Factory.h"
#include "EditorReimportHandler.h"
#include "CaneFactory.generated.h"

UCLASS()
class UCaneFactory : public UFactory, public FReimportHandler
{
    GENERATED_BODY()
public:
    UCaneFactory();
    virtual bool FactoryCanImport(const FString& Filename) override;
    virtual UObject* FactoryCreateFile(UClass* Class, UObject* Parent, FName Name, EObjectFlags Flags,
        const FString& Filename, const TCHAR* Parms, FFeedbackContext* Warn, bool& Cancelled) override;
    virtual bool CanReimport(UObject* Object, TArray<FString>& Filenames) override;
    virtual void SetReimportPaths(UObject* Object, const TArray<FString>& Paths) override;
    virtual EReimportResult::Type Reimport(UObject* Object) override;
private:
    bool Import(class UCaneAsset& Asset, const FString& Filename, FString& Error);
};
